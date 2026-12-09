import { parseJson } from "ziran";
import { isObject } from "../../../modules/json/json";
import type { RemoteWrite } from "../../../modules/sync/inbox";
import { byteLength, decodeUtf8, encodeUtf8 } from "../../../modules/text/utf8";
import { formatUtc } from "../../../modules/time/utc";
import { dayName } from "./changes";
import {
  DIARY_EMBED_ALT_MAX,
  DIARY_EMBED_NAME_MAX,
  diaryFileNameValid,
  diaryLibraryPathValid,
  embedAt,
  sliceBytes
} from "./embeds";
import {
  legacyPhotoPrefix,
  mediaCollection,
  photoAvailable,
  photoCollection,
  photoHash
} from "./library";
import type { DiaryPhotoReference } from "./records";

export interface DiaryGalleryItem extends DiaryPhotoReference {
  // The trusted resolver's original content hash, or empty while unavailable.
  hash: string;
}

export interface DiaryEmbedEdit {
  start: number;
  end: number;
  replacement: string;
  cursor: number;
}

const galleryLimit = 64;
// Breeze's media.query exposed the first 128 rows of the date query to Diary.
const queryLimit = 128;

interface LibraryPhoto {
  hash: string;
  name: string;
  format: string;
  taken: string | undefined;
}

function readLibraryPhoto(
  row: RemoteWrite,
  day: string,
  owned: Record<string, boolean>
): LibraryPhoto | undefined {
  if (row.deleted_at !== 0) {
    return undefined;
  }
  const entity = row.collection === photoCollection;
  let hash = row.id;
  let document = row.document;
  if (!entity) {
    if (
      row.collection !== mediaCollection ||
      row.id.slice(0, legacyPhotoPrefix.length) !== legacyPhotoPrefix
    ) {
      return undefined;
    }
    hash = row.id.slice(legacyPhotoPrefix.length);
    // An Entity row owns its hash, including permanent deletions and Trash.
    if (owned[hash]) {
      return undefined;
    }
    const wrapper = parseJson(document);
    if (
      !wrapper.ok ||
      !isObject(wrapper.value) ||
      wrapper.value.key !== row.id ||
      typeof wrapper.value.value !== "string"
    ) {
      return undefined;
    }
    document = wrapper.value.value;
  }
  if (!photoAvailable(hash, entity ? row : undefined, entity ? undefined : document)) {
    return undefined;
  }
  const parsed = parseJson(document);
  if (!parsed.ok || !isObject(parsed.value)) {
    return undefined;
  }
  const photo = parsed.value;
  // The library query treats missing, false and zero trash flags alike.
  const trashed = photo.trashed;
  if (trashed !== undefined && trashed !== null && trashed !== false && trashed !== 0) {
    return undefined;
  }
  const utc =
    entity && typeof photo.taken_at === "number"
      ? formatUtc(Math.floor(photo.taken_at) * 1000)
      : "";
  if ((photo.day ?? utc.slice(0, 10)) !== day) {
    return undefined;
  }
  const compression = photo.compression;
  if (
    entity &&
    isObject(compression) &&
    compression.version === 1 &&
    photoHash(compression.source)
  ) {
    return undefined;
  }
  const type = typeof photo.type === "string" ? photo.type : "";
  const format = entity ? (type === "image/jpeg" ? "jpg" : type.slice(6)) : type;
  const taken = photo.taken ?? (utc === "" ? undefined : utc.slice(0, 19));
  return {
    hash,
    name: typeof photo.name === "string" ? photo.name : "",
    format,
    taken: typeof taken === "string" ? taken : undefined
  };
}

function newer(left: LibraryPhoto, right: LibraryPhoto): boolean {
  if (left.taken === right.taken) {
    return left.hash > right.hash;
  }
  return (
    left.taken !== undefined && (right.taken === undefined || left.taken > right.taken)
  );
}

// Keep only the original query's newest rows, in capture time and hash order.
function libraryPhotos(day: string, rows: RemoteWrite[]): LibraryPhoto[] {
  const owned: Record<string, boolean> = {};
  for (let index = 0; index < rows.length; index++) {
    const row = rows[index];
    if (row.collection === photoCollection && photoHash(row.id)) {
      owned[row.id] = true;
    }
  }
  const photos: LibraryPhoto[] = [];
  for (let index = 0; index < rows.length; index++) {
    const photo = readLibraryPhoto(rows[index], day, owned);
    if (photo === undefined) {
      continue;
    }
    let at = photos.length;
    while (at > 0 && newer(photo, photos[at - 1])) {
      at--;
    }
    if (at === queryLimit) {
      continue;
    }
    if (photos.length < queryLimit) {
      photos.push(photo);
    }
    for (let move = photos.length - 1; move > at; move--) {
      photos[move] = photos[move - 1];
    }
    photos[at] = photo;
  }
  return photos;
}

// The rows are current, authenticated records of one account. Resolve against
// that same account's originals so a preview hash cannot split an alias.
export function diaryDayPhotos(
  day: number,
  text: string,
  rows: RemoteWrite[],
  resolve: (destination: string) => { hash: string } | undefined
): DiaryGalleryItem[] {
  const items: DiaryGalleryItem[] = [];
  const date = dayName(day);
  if (date === "") {
    return items;
  }
  const destinations: Record<string, boolean> = {};
  const hashes: Record<string, boolean> = {};
  function add(destination: string, name: string): void {
    if (destinations[destination]) {
      return;
    }
    destinations[destination] = true;
    const resolved = resolve(destination);
    const hash =
      resolved !== undefined && photoHash(resolved.hash) ? resolved.hash : "";
    if (hash !== "") {
      if (hashes[hash]) {
        return;
      }
      hashes[hash] = true;
    }
    items.push({ destination, name, hash });
  }

  const library = libraryPhotos(date, rows);
  const prefix =
    "photos/" +
    date.slice(0, 4) +
    "/" +
    date.slice(5, 7) +
    "/" +
    date.slice(8, 10) +
    "/";
  for (let i = 0; i < library.length && items.length < galleryLimit; i++) {
    const photo = library[i];
    const destination = prefix + photo.hash + "." + photo.format;
    if (diaryLibraryPathValid(encodeUtf8(destination))) {
      add(destination, photo.name);
    }
  }
  if (items.length < galleryLimit) {
    const bytes = encodeUtf8(text);
    for (let i = 0; i < bytes.length && items.length < galleryLimit; i++) {
      if (bytes[i] !== 33 || bytes[i + 1] !== 91) {
        continue;
      }
      const embed = embedAt(bytes, i);
      if (embed.valid) {
        const destination = decodeUtf8(
          sliceBytes(bytes, embed.destinationStart, embed.targetEnd)
        );
        const name = decodeUtf8(sliceBytes(bytes, embed.altStart, embed.altEnd));
        if (destination !== undefined && name !== undefined) {
          add(destination, name);
        }
        i = embed.end - 1;
      }
    }
  }
  return items;
}

function highSurrogate(code: number): boolean {
  return code >= 0xd800 && code <= 0xdbff;
}

function lowSurrogate(code: number): boolean {
  return code >= 0xdc00 && code <= 0xdfff;
}

// Keep Diary's alt byte budget and whole characters. Double backslashes so
// a name cannot escape the generated closing bracket.
export function diaryEmbedLine(destination: string, name: string): string | undefined {
  if (
    destination.length > 6 + DIARY_EMBED_NAME_MAX ||
    (destination.slice(0, 6) === "diary:"
      ? !diaryFileNameValid(encodeUtf8(destination.slice(6)))
      : !diaryLibraryPathValid(encodeUtf8(destination)))
  ) {
    return undefined;
  }
  let alt = "";
  let written = 0;
  for (let at = 0; at < name.length;) {
    const code = name.charCodeAt(at);
    const pair = highSurrogate(code) && lowSurrogate(name.charCodeAt(at + 1));
    const width = pair ? 2 : 1;
    let character = name.slice(at, at + width);
    if (
      code < 32 ||
      code === 91 ||
      code === 93 ||
      (!pair && (highSurrogate(code) || lowSurrogate(code)))
    ) {
      character = " ";
    } else if (code === 92) {
      character = "\\\\";
    }
    const size = byteLength(character);
    if (written + size > DIARY_EMBED_ALT_MAX) {
      break;
    }
    alt += character;
    written += size;
    at += width;
  }
  return "![" + alt + "](" + destination + ")";
}

// UTF-16 equivalents of the released edit's byte offsets. At LF, consume the
// existing separator so the caret lands at the next source line's start.
export function diaryEmbedInsertion(
  text: string,
  at: number,
  destination: string,
  name: string
): DiaryEmbedEdit | undefined {
  const line = diaryEmbedLine(destination, name);
  if (line === undefined) {
    return undefined;
  }
  let start = at === at ? Math.floor(Math.max(0, Math.min(at, text.length))) : 0;
  if (
    lowSurrogate(text.charCodeAt(start)) &&
    highSurrogate(text.charCodeAt(start - 1))
  ) {
    start--;
  }
  const end = text.charAt(start) === "\n" ? start + 1 : start;
  const prefix = start > 0 && text.charAt(start - 1) !== "\n" ? "\n" : "";
  const replacement = prefix + line + "\n";
  return { start, end, replacement, cursor: start + replacement.length };
}
