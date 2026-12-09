// Diary-owned v1 record provider: the original Diary (Breeze) sync records,
// ported from src/apps/diary_records.zi and the day qualification of
// apps/diary/src/native/diary_achievements.zi. Pure and typed: the caller
// supplies the account's decrypted records and whether a media library hash
// exists; encrypted transport, account scoping, persistence and UI stay
// outside this module.
//
// Record keys, entry metadata and byte validation are the original's:
//
// - cell.diary.file.NAME carries an entry. A day document (YYYY-MM-DD.json)
//   syncs its bytes as hex chunks beside the entry, cell.diary.chunk.HASH.N,
//   and becomes readable only when all chunks and its hash validate.
// - A day manifest is {"hash":"<64 hex>","count":<chunks>,"size":<bytes>};
//   a media entry is {"hash":"<64 hex>","size":<bytes>}, optionally with
//   "blob" and "key" (a sealed copy's SHA-256 and key) or "photo". Entries
//   with "count" are day documents, never media.
// - A day document is version 1: {"version":1,"date":"YYYY-MM-DD",
//   "text":"...","photos":[{"file":"...","name":"..."}]}. The text is the
//   entry, in Markdown; "photos" lists the Diary files older versions show.

import { digestSha256 } from "../../../modules/crypto/sha256";
import { encodeHex } from "../../../modules/bytes/hex";
import { lastDayOfMonth } from "../../../modules/time/calendar";
import { decodeUtf8, encodeUtf8 } from "../../../modules/text/utf8";
import {
  DIARY_EMBED_NAME_MAX,
  DiaryEmbed,
  diaryFileNameValid,
  diaryLibraryPathValid,
  embedAt,
  lowerHex64,
  mediaPlaceHash,
  sliceBytes
} from "./embeds";
import {
  arrayCount,
  elementAt,
  fieldAt,
  readNumber,
  readStringBytes,
  space,
  valueEnd
} from "./json";

const DIARY_CHUNK_BYTES = 1024;
const DIARY_FILE_LIMIT = 16777216;
const DIARY_FILE_PREFIX = "cell.diary.file.";
const DIARY_CHUNK_PREFIX = "cell.diary.chunk.";

const HASH_FIELD = [104, 97, 115, 104];
const COUNT_FIELD = [99, 111, 117, 110, 116];
const SIZE_FIELD = [115, 105, 122, 101];
const VERSION_FIELD = [118, 101, 114, 115, 105, 111, 110];
const DATE_FIELD = [100, 97, 116, 101];
const TEXT_FIELD = [116, 101, 120, 116];
const NAME_FIELD = [110, 97, 109, 101];
const PHOTOS_FIELD = [112, 104, 111, 116, 111, 115];
const FILE_FIELD = [102, 105, 108, 101];
const BLOB_FIELD = [98, 108, 111, 98];
const KEY_FIELD = [107, 101, 121];
const JSON_SUFFIX = [46, 106, 115, 111, 110];

function asciiBytes(text: string): number[] {
  const bytes: number[] = [];
  for (let index = 0; index < text.length; index++) {
    bytes.push(text.charCodeAt(index));
  }
  return bytes;
}

function asciiText(bytes: number[]): string {
  let text = "";
  for (let index = 0; index < bytes.length; index++) {
    text += String.fromCharCode(bytes[index]);
  }
  return text;
}

function hasTextPrefix(text: string, prefix: string): boolean {
  if (text.length < prefix.length) {
    return false;
  }
  for (let index = 0; index < prefix.length; index++) {
    if (text.charAt(index) !== prefix.charAt(index)) {
      return false;
    }
  }
  return true;
}

function padDigits(value: number, width: number): string {
  let text = value.toString();
  while (text.length < width) {
    text = "0" + text;
  }
  return text;
}

function equalsBytes(left: number[], right: number[]): boolean {
  if (left.length !== right.length) {
    return false;
  }
  for (let index = 0; index < left.length; index++) {
    if (left[index] !== right[index]) {
      return false;
    }
  }
  return true;
}

function nibbleValue(code: number): number {
  if (code >= 48 && code <= 57) {
    return code - 48;
  }
  if (code >= 97 && code <= 102) {
    return code - 87;
  }
  if (code >= 65 && code <= 70) {
    return code - 55;
  }
  return -1;
}

// The bytes a chunk's hex record holds, or undefined. The original's
// HexToBytes accepts upper and lower case digits and needs an exact length.
function hexToBytes(hex: number[]): number[] | undefined {
  const bytes: number[] = [];
  for (let at = 0; at < hex.length; at += 2) {
    const high = nibbleValue(hex[at]);
    const low = nibbleValue(hex[at + 1]);
    if (high < 0 || low < 0) {
      return undefined;
    }
    bytes.push(high * 16 + low);
  }
  return bytes;
}

// DateValid of the original: years 1-9999 with real months and days.
function dateValid(year: number, month: number, day: number): boolean {
  if (year < 1 || year > 9999 || month < 1 || month > 12 || day < 1) {
    return false;
  }
  return day <= lastDayOfMonth(year, month);
}

// AchievementParseDay of the original: YYYY-MM-DD as the civil YYYYMMDD
// number, or 0.
function parseDay(text: number[]): number {
  if (text.length < 10 || text[4] !== 45 || text[7] !== 45) {
    return 0;
  }
  let day = 0;
  for (let index = 0; index < 10; index++) {
    if (index === 4 || index === 7) {
      continue;
    }
    const code = text[index];
    if (code < 48 || code > 57) {
      return 0;
    }
    day = day * 10 + code - 48;
  }
  if (
    Math.floor(day / 10000) < 1 ||
    !dateValid(Math.floor(day / 10000), Math.floor(day / 100) % 100, day % 100)
  ) {
    return 0;
  }
  return day;
}

// DiaryRecordRead of the original: the day document's bytes, reassembled
// from its hex chunks and readable only when all chunks, its size and its
// hash validate, or undefined.
function readRecord(name: string, files: Record<string, string>): number[] | undefined {
  const manifest = encodeUtf8(files[DIARY_FILE_PREFIX + name] ?? "");
  const hashBytes = readStringBytes(manifest, fieldAt(manifest, 0, HASH_FIELD), 64);
  const parts = readNumber(manifest, fieldAt(manifest, 0, COUNT_FIELD));
  const size = readNumber(manifest, fieldAt(manifest, 0, SIZE_FIELD));
  if (
    hashBytes === undefined ||
    hashBytes.length !== 64 ||
    !parts.valid ||
    !size.valid ||
    size.value < 1 ||
    size.value > DIARY_FILE_LIMIT ||
    parts.value !==
      Math.floor((Math.trunc(size.value) + DIARY_CHUNK_BYTES - 1) / DIARY_CHUNK_BYTES)
  ) {
    return undefined;
  }
  const hash = decodeUtf8(hashBytes);
  if (hash === undefined) {
    return undefined;
  }
  const document: number[] = [];
  for (let index = 0; index < parts.value; index++) {
    const chunk = files[DIARY_CHUNK_PREFIX + hash + "." + index];
    if (chunk === undefined) {
      return undefined;
    }
    const hex = encodeUtf8(chunk);
    const count = Math.floor(hex.length / 2);
    if (hex.length === 0 || hex.length % 2 !== 0 || count > DIARY_CHUNK_BYTES) {
      return undefined;
    }
    const bytes = hexToBytes(hex);
    if (bytes === undefined) {
      return undefined;
    }
    for (let at = 0; at < bytes.length; at++) {
      document.push(bytes[at]);
    }
  }
  // The original compares the assembled length against size truncated to
  // s64, so a fractional size accepts its whole-byte length.
  if (document.length !== Math.trunc(size.value)) {
    return undefined;
  }
  const digest = digestSha256(document);
  if (digest === undefined || encodeHex(digest) !== hash) {
    return undefined;
  }
  return document;
}

// DiaryMediaParse of the original, reduced to the validity a photo check
// needs: an entry without chunks, of a plausible size, whose hash - and, when
// a sealed copy is named, its blob and key - are 64 lowercase hex digits.
// Whether "photo" points at the account's entity data does not change it.
function mediaEntryValid(entry: number[]): boolean {
  if (entry.length === 0 || fieldAt(entry, 0, COUNT_FIELD) >= 0) {
    return false;
  }
  const size = readNumber(entry, fieldAt(entry, 0, SIZE_FIELD));
  const hash = readStringBytes(entry, fieldAt(entry, 0, HASH_FIELD), 64);
  if (
    hash === undefined ||
    hash.length !== 64 ||
    !lowerHex64(hash) ||
    !size.valid ||
    size.value < 1 ||
    size.value > DIARY_FILE_LIMIT
  ) {
    return false;
  }
  if (fieldAt(entry, 0, BLOB_FIELD) >= 0) {
    const blob = readStringBytes(entry, fieldAt(entry, 0, BLOB_FIELD), 64);
    const key = readStringBytes(entry, fieldAt(entry, 0, KEY_FIELD), 64);
    if (
      blob === undefined ||
      blob.length !== 64 ||
      !lowerHex64(blob) ||
      key === undefined ||
      key.length !== 64 ||
      !lowerHex64(key)
    ) {
      return false;
    }
  }
  return true;
}

// AchievementDiaryPhoto of the original: whether a photo target qualifies.
// A library place qualifies when its hash exists in the account's media
// library; a Diary file qualifies when its own record entry is valid.
function diaryPhoto(
  target: number[],
  library: boolean,
  files: Record<string, string>,
  mediaExists: (hash: string) => boolean
): boolean {
  if (library) {
    const hash = mediaPlaceHash(target);
    if (hash === undefined) {
      return false;
    }
    return mediaExists(asciiText(hash));
  }
  if (!diaryFileNameValid(target)) {
    return false;
  }
  const entry = encodeUtf8(files[DIARY_FILE_PREFIX + asciiText(target)] ?? "");
  return mediaEntryValid(entry);
}

interface DiaryEntryOf {
  day: number;
  photo: boolean;
  qualified: boolean;
}

// DiaryEntryOf of the original: a saved document's day, whether it shows a
// photo, and whether it is a real entry - authored text or a valid photo.
// `day` is 0 when the name is not a day's document.
function diaryEntryOf(
  name: number[],
  document: number[] | undefined,
  files: Record<string, string>,
  mediaExists: (hash: string) => boolean
): DiaryEntryOf {
  const entry: DiaryEntryOf = { day: 0, photo: false, qualified: false };
  if (
    name.length !== 15 ||
    !equalsBytes(sliceBytes(name, 10, name.length), JSON_SUFFIX)
  ) {
    return entry;
  }
  const day = parseDay(sliceBytes(name, 0, 10));
  const bytes = document ?? [];
  if (day === 0 || bytes.length > DIARY_FILE_LIMIT) {
    return entry;
  }
  entry.day = day;
  const end = valueEnd(bytes, space(bytes, 0), 0);
  if (end < 0 || space(bytes, end) !== bytes.length) {
    return entry;
  }
  const version = readNumber(bytes, fieldAt(bytes, 0, VERSION_FIELD));
  const date = readStringBytes(bytes, fieldAt(bytes, 0, DATE_FIELD), 10);
  if (
    !version.valid ||
    version.value !== 1 ||
    date === undefined ||
    date.length !== 10 ||
    !equalsBytes(date, sliceBytes(name, 0, 10))
  ) {
    return entry;
  }
  const text = readStringBytes(bytes, fieldAt(bytes, 0, TEXT_FIELD), DIARY_FILE_LIMIT);
  if (text === undefined) {
    return entry;
  }
  let authored = false;
  let offset = 0;
  while (offset < text.length) {
    const embed: DiaryEmbed = embedAt(text, offset);
    if (embed.valid) {
      if (
        diaryPhoto(
          sliceBytes(text, embed.targetStart, embed.targetEnd),
          embed.library,
          files,
          mediaExists
        )
      ) {
        entry.photo = true;
      }
      offset = embed.end;
      continue;
    }
    // A broken image by itself is not authored journal text.
    if (text[offset] === 33 && offset + 1 < text.length && text[offset + 1] === 91) {
      while (offset < text.length && text[offset] !== 10) {
        offset++;
      }
      continue;
    }
    const code = text[offset];
    if (
      code > 32 &&
      code !== 42 &&
      code !== 95 &&
      code !== 35 &&
      code !== 62 &&
      code !== 96 &&
      code !== 126 &&
      code !== 45
    ) {
      authored = true;
    }
    offset++;
  }
  const photos = fieldAt(bytes, 0, PHOTOS_FIELD);
  const count = arrayCount(bytes, photos);
  for (let index = 0; index < count; index++) {
    const row = elementAt(bytes, photos, index);
    const file = readStringBytes(
      bytes,
      fieldAt(bytes, row, FILE_FIELD),
      DIARY_EMBED_NAME_MAX
    );
    if (file === undefined) {
      continue;
    }
    // The original reads the row's file with TextUntilNul: the bytes before
    // the first NUL byte are the name the photo check sees.
    let end = 0;
    while (end < file.length && file[end] !== 0) {
      end++;
    }
    if (end > 0 && diaryPhoto(sliceBytes(file, 0, end), false, files, mediaExists)) {
      entry.photo = true;
    }
  }
  entry.qualified = authored || entry.photo;
  return entry;
}

// Every day of the account with a real entry - authored text or a valid
// photo - oldest first, from the synced documents, so a newly linked habit
// brings its earlier days along. Days whose document does not verify or does
// not qualify are left out; broken or missing media does not qualify.
export function diaryDays(
  files: Record<string, string>,
  mediaExists: (hash: string) => boolean
): number[] {
  const days: number[] = [];
  const keys = Object.keys(files);
  for (let index = 0; index < keys.length; index++) {
    const key = keys[index];
    if (!hasTextPrefix(key, DIARY_FILE_PREFIX)) {
      continue;
    }
    const name = key.slice(DIARY_FILE_PREFIX.length);
    const nameBytes = encodeUtf8(name);
    const entry = diaryEntryOf(nameBytes, readRecord(name, files), files, mediaExists);
    if (entry.qualified) {
      days.push(entry.day);
    }
  }
  // Insertion sort, oldest first: the Ziran checker has no Array.sort.
  for (let index = 1; index < days.length; index++) {
    const day = days[index];
    let before = index - 1;
    while (before >= 0 && days[before] > day) {
      days[before + 1] = days[before];
      before--;
    }
    days[before + 1] = day;
  }
  return days;
}

// The day's verified JSON document bytes as text, or undefined when the day
// is not a civil date, the record is missing or the chunks, size or hash do
// not validate. Verification is byte-level only: whether the document is a
// well-formed, qualifying entry is diaryDays' question.
export function diaryDay(
  files: Record<string, string>,
  day: number
): string | undefined {
  if (day !== Math.floor(day) || day < 10101 || day > 99991231) {
    return undefined;
  }
  const year = Math.floor(day / 10000);
  const month = Math.floor(day / 100) % 100;
  const dayOfMonth = day % 100;
  if (!dateValid(year, month, dayOfMonth)) {
    return undefined;
  }
  const name =
    padDigits(year, 4) +
    "-" +
    padDigits(month, 2) +
    "-" +
    padDigits(dayOfMonth, 2) +
    ".json";
  const document = readRecord(name, files);
  if (document === undefined) {
    return undefined;
  }
  return decodeUtf8(document);
}

// The validated entry text of a day document, the original editor's Load
// path: the document must be one complete JSON value whose first version is
// 1, whose first date names `day`, whose photos value is a valid array with
// each row naming a valid Diary file and a string name, and whose text is a
// string; the text's decoded bytes come back as text. undefined when any
// check fails or the text bytes are not valid UTF-8.
export interface DiaryPhotoReference {
  destination: string;
  name: string;
}

export interface DiaryDayEntry {
  text: string;
  photos: DiaryPhotoReference[];
}

export function diaryDayEntry(
  document: string,
  day: number
): DiaryDayEntry | undefined {
  if (day !== Math.floor(day) || day < 10101 || day > 99991231) {
    return undefined;
  }
  const year = Math.floor(day / 10000);
  const month = Math.floor(day / 100) % 100;
  const dayOfMonth = day % 100;
  if (!dateValid(year, month, dayOfMonth)) {
    return undefined;
  }
  const iso =
    padDigits(year, 4) + "-" + padDigits(month, 2) + "-" + padDigits(dayOfMonth, 2);
  const bytes = encodeUtf8(document);
  if (space(bytes, valueEnd(bytes, 0, 0)) !== bytes.length) {
    return undefined;
  }
  const version = readNumber(bytes, fieldAt(bytes, 0, VERSION_FIELD));
  if (!version.valid || version.value !== 1) {
    return undefined;
  }
  const date = readStringBytes(bytes, fieldAt(bytes, 0, DATE_FIELD), bytes.length);
  if (date === undefined || !equalsBytes(date, asciiBytes(iso))) {
    return undefined;
  }
  const textAt = fieldAt(bytes, 0, TEXT_FIELD);
  if (textAt < 0 || bytes[textAt] !== 34) {
    return undefined;
  }
  const photos = fieldAt(bytes, 0, PHOTOS_FIELD);
  const count = arrayCount(bytes, photos);
  if (count < 0) {
    return undefined;
  }
  const references: DiaryPhotoReference[] = [];
  for (let index = 0; index < count; index++) {
    const row = elementAt(bytes, photos, index);
    const file = readStringBytes(bytes, fieldAt(bytes, row, FILE_FIELD), bytes.length);
    if (file === undefined || !diaryFileNameValid(file)) {
      return undefined;
    }
    const label = fieldAt(bytes, row, NAME_FIELD);
    if (label < 0 || bytes[label] !== 34) {
      return undefined;
    }
    const labelBytes = readStringBytes(bytes, label, bytes.length);
    const name = labelBytes === undefined ? undefined : decodeUtf8(labelBytes);
    const destination = decodeUtf8(file);
    if (name !== undefined && destination !== undefined) {
      references.push({ destination: "diary:" + destination, name });
    }
  }
  const text = readStringBytes(bytes, textAt, bytes.length);
  if (text === undefined) {
    return undefined;
  }
  const content = decodeUtf8(text);
  return content === undefined ? undefined : { text: content, photos: references };
}

export function diaryEntryText(document: string, day: number): string | undefined {
  const entry = diaryDayEntry(document, day);
  return entry === undefined ? undefined : entry.text;
}

export function diaryPhotoReferences(
  content: string,
  saved: DiaryPhotoReference[]
): DiaryPhotoReference[] {
  const bytes = encodeUtf8(content);
  const references: DiaryPhotoReference[] = [];
  const seen: Record<string, boolean> = {};
  for (let i = 0; i < bytes.length; i++) {
    if (bytes[i] !== 33 || bytes[i + 1] !== 91) {
      continue;
    }
    const embed = embedAt(bytes, i);
    if (!embed.valid) {
      continue;
    }
    const target = decodeUtf8(sliceBytes(bytes, embed.targetStart, embed.targetEnd));
    const name = decodeUtf8(sliceBytes(bytes, embed.altStart, embed.altEnd));
    if (target !== undefined && name !== undefined) {
      const destination = embed.library ? target : "diary:" + target;
      if (!seen[destination]) {
        seen[destination] = true;
        references.push({ destination, name });
      }
    }
    i = embed.end - 1;
  }
  for (let i = 0; i < saved.length; i++) {
    const photo = saved[i];
    if (!seen[photo.destination]) {
      seen[photo.destination] = true;
      references.push(photo);
    }
  }
  return references;
}
