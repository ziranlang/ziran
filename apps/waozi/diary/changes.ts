import { parseJson } from "ziran";
import { encodeHex } from "../../../modules/bytes/hex";
import { sha256 } from "../../../modules/crypto/sha256";
import { memberText, objectMembers } from "../../../modules/json/members";
import { concat } from "../../../modules/text/concat";
import { encodeUtf8 } from "../../../modules/text/utf8";
import { calendarDate, dayOrdinal } from "../../../modules/time/calendar";

export const diaryCollection = "private.inbe.v1.cells";
export const diaryFilePrefix = "cell.diary.file.";
export const diaryChunkPrefix = "cell.diary.chunk.";
const dayLimit = 16777216;
const chunkSize = 1024;

export function diaryCellId(id: string): boolean {
  return (
    (id.length > diaryFilePrefix.length &&
      id.slice(0, diaryFilePrefix.length) === diaryFilePrefix) ||
    (id.length > diaryChunkPrefix.length &&
      id.slice(0, diaryChunkPrefix.length) === diaryChunkPrefix)
  );
}

export function dayName(day: number): string {
  if (
    Math.floor(day) !== day ||
    day < 10101 ||
    day > 99991231 ||
    calendarDate(dayOrdinal(day)) !== day
  ) {
    return "";
  }
  const digits = String(100000000 + day).slice(1);
  return digits.slice(0, 4) + "-" + digits.slice(4, 6) + "-" + digits.slice(6);
}

export function diaryFileKey(day: number): string {
  const date = dayName(day);
  return date === "" ? "" : diaryFilePrefix + date + ".json";
}

export interface DiaryFile {
  key: string;
  value: string;
}

// Use the original day format and upload ordering. A replacement manifest is
// published after every content-addressed chunk it names is present.
export function writeDiaryDay(
  day: number,
  previous: string,
  text: string
): DiaryFile[] | undefined {
  const date = dayName(day);
  if (date === "") {
    return undefined;
  }
  let document = JSON.stringify({ version: 1, date, text, photos: [] });
  if (previous !== "") {
    const members = objectMembers(previous);
    if (members === undefined) {
      return undefined;
    }
    const version = parseJson(memberText(members, "version") ?? "").value;
    const savedDate = parseJson(memberText(members, "date") ?? "").value;
    const savedText = parseJson(memberText(members, "text") ?? "").value;
    if (version !== 1 || savedDate !== date || typeof savedText !== "string") {
      return undefined;
    }
    if (savedText === text) {
      return [];
    }
    const parts = ["{"];
    let replaced: boolean = false;
    for (let i = 0; i < members.length; i++) {
      const member = members[i];
      const replace: boolean = !replaced && member.name === "text";
      if (i > 0) {
        parts.push(",");
      }
      parts.push(
        JSON.stringify(member.name) +
          ":" +
          (replace ? JSON.stringify(text) : member.text)
      );
      replaced = replaced || replace;
    }
    parts.push("}");
    document = concat(parts);
  }
  const bytes = encodeUtf8(document);
  if (bytes.length < 1 || bytes.length > dayLimit) {
    return undefined;
  }
  const hash = sha256(document),
    files: DiaryFile[] = [];
  for (let start = 0; start < bytes.length; start += chunkSize) {
    const end = Math.min(start + chunkSize, bytes.length),
      chunk: number[] = [];
    for (let at = start; at < end; at++) {
      chunk.push(bytes[at]);
    }
    files.push({
      key: diaryChunkPrefix + hash + "." + start / chunkSize,
      value: encodeHex(chunk)
    });
  }
  const manifest = { hash, count: files.length, size: bytes.length };
  files.push({
    key: diaryFilePrefix + date + ".json",
    value: JSON.stringify(manifest)
  });
  return files;
}
