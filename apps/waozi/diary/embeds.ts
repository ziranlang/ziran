// Reading side of Diary's Markdown photo embeds and the name and place rules
// they rely on, ported from the original Breeze
// apps/diary/src/native/diary_markdown.zi plus the library place rules of
// src/apps/media_store.zi. An embed is a CommonMark image whose destination
// names a photo: ![ALT](photos/YYYY/MM/DD/SHA256.EXT) for a photo of the
// account's media library or ![ALT](diary:FILE) for a Diary file. Everything
// is byte-oriented over UTF-8, like the original.

export const DIARY_EMBED_NAME_MAX = 200;
export const DIARY_EMBED_ALT_MAX = 200;

export interface DiaryEmbed {
  valid: boolean;
  // The image's bytes, from its ! to its closing parenthesis.
  start: number;
  end: number;
  // Its line, without the line break.
  lineStart: number;
  lineEnd: number;
  altStart: number;
  altEnd: number;
  // The destination, without angle brackets, ends with its target: the
  // Diary file's name after diary:, or the whole library place.
  destinationStart: number;
  targetStart: number;
  targetEnd: number;
  // A photo of the account's media library (photos/...) or a Diary file
  // (diary:).
  library: boolean;
}

function hasPrefix(bytes: number[], text: string): boolean {
  if (bytes.length < text.length) {
    return false;
  }
  for (let index = 0; index < text.length; index++) {
    if (bytes[index] !== text.charCodeAt(index)) {
      return false;
    }
  }
  return true;
}

function equalsText(bytes: number[], text: string): boolean {
  if (bytes.length !== text.length) {
    return false;
  }
  return hasPrefix(bytes, text);
}

// The bytes in [start, end), built with a loop: the Ziran checker has no
// Array.slice.
export function sliceBytes(bytes: number[], start: number, end: number): number[] {
  const out: number[] = [];
  for (let index = start; index < end; index++) {
    out.push(bytes[index]);
  }
  return out;
}

// 64 lowercase hexadecimal digits. The original's DiaryHex64,
// DiaryMediaKeyValid and MediaHashValid are this same rule.
export function lowerHex64(bytes: number[]): boolean {
  if (bytes.length !== 64) {
    return false;
  }
  for (let index = 0; index < bytes.length; index++) {
    const code = bytes[index];
    const digit = code >= 48 && code <= 57;
    const letter = code >= 97 && code <= 102;
    if (!digit && !letter) {
      return false;
    }
  }
  return true;
}

// A Diary file's name, as the host stores it.
export function diaryFileNameValid(name: number[]): boolean {
  if (
    name.length === 0 ||
    name.length > DIARY_EMBED_NAME_MAX ||
    equalsText(name, ".") ||
    equalsText(name, "..")
  ) {
    return false;
  }
  for (let index = 0; index < name.length; index++) {
    const code = name[index];
    const digit = code >= 48 && code <= 57;
    const letter = code >= 97 && code <= 122;
    if (!digit && !letter && code !== 45 && code !== 46) {
      return false;
    }
  }
  return true;
}

function digitsValid(value: number[]): boolean {
  for (let index = 0; index < value.length; index++) {
    if (value[index] < 48 || value[index] > 57) {
      return false;
    }
  }
  return true;
}

// The photo types the library keeps.
function photoTypeValid(format: number[]): boolean {
  return (
    equalsText(format, "jpg") ||
    equalsText(format, "png") ||
    equalsText(format, "webp") ||
    equalsText(format, "gif")
  );
}

// A library photo's place: photos/YYYY/MM/DD/<sha256>.<type>, its day as the
// Photos gallery groups it.
export function diaryLibraryPathValid(path: number[]): boolean {
  if (
    path.length < 86 ||
    path.length > 87 ||
    !hasPrefix(path, "photos/") ||
    path[11] !== 47 ||
    path[14] !== 47 ||
    path[17] !== 47 ||
    path[82] !== 46
  ) {
    return false;
  }
  if (
    !digitsValid(sliceBytes(path, 7, 11)) ||
    !digitsValid(sliceBytes(path, 12, 14)) ||
    !digitsValid(sliceBytes(path, 15, 17))
  ) {
    return false;
  }
  const month = (path[12] - 48) * 10 + path[13] - 48;
  const day = (path[15] - 48) * 10 + path[16] - 48;
  if (month < 1 || month > 12 || day < 1 || day > 31) {
    return false;
  }
  return (
    lowerHex64(sliceBytes(path, 18, 82)) &&
    photoTypeValid(sliceBytes(path, 83, path.length))
  );
}

// The SHA-256 a place in the library names, or undefined. The day and type
// it names are not checked against the photo's record: the hash alone finds
// the photo.
export function mediaPlaceHash(place: number[]): number[] | undefined {
  if (
    place.length < 86 ||
    place.length > 87 ||
    !hasPrefix(place, "photos/") ||
    place[11] !== 47 ||
    place[14] !== 47 ||
    place[17] !== 47 ||
    place[82] !== 46
  ) {
    return undefined;
  }
  for (let index = 7; index <= 16; index++) {
    if (index === 11 || index === 14) {
      continue;
    }
    if (place[index] < 48 || place[index] > 57) {
      return undefined;
    }
  }
  const hash = sliceBytes(place, 18, 82);
  if (!lowerHex64(hash)) {
    return undefined;
  }
  return hash;
}

function lineEnd(text: number[], start: number): number {
  let end = start;
  while (end < text.length && text[end] !== 10) {
    end++;
  }
  return end;
}

function lineStart(text: number[], at: number): number {
  let start = at;
  if (start > text.length) {
    start = text.length;
  }
  while (start > 0 && text[start - 1] !== 10) {
    start--;
  }
  return start;
}

function blank(code: number): boolean {
  return code === 32 || code === 9;
}

function skipBlank(text: number[], at: number, end: number): number {
  let cursor = at;
  while (cursor < end && blank(text[cursor])) {
    cursor++;
  }
  return cursor;
}

// Whether the ! at `at` is escaped by an odd run of backslashes on its line.
function escaped(text: number[], at: number, from: number): boolean {
  let slashes = 0;
  let cursor = at - 1;
  while (cursor >= from && text[cursor] === 92) {
    slashes++;
    cursor--;
  }
  return slashes % 2 === 1;
}

// Where an image's title that opens at `at` ends, after its closing quote
// or parenthesis, or -1 when it does not close on the line.
function titleEnd(text: number[], at: number, end: number): number {
  let closing = text[at];
  if (closing === 40) {
    closing = 41;
  }
  let cursor = at + 1;
  while (cursor < end) {
    if (text[cursor] === 92 && cursor + 1 < end) {
      cursor += 2;
      continue;
    }
    if (text[cursor] === closing) {
      return cursor + 1;
    }
    if (text[at] === 40 && text[cursor] === 40) {
      return -1;
    }
    cursor++;
  }
  return -1;
}

function invalidEmbed(): DiaryEmbed {
  return {
    valid: false,
    start: 0,
    end: 0,
    lineStart: 0,
    lineEnd: 0,
    altStart: 0,
    altEnd: 0,
    destinationStart: 0,
    targetStart: 0,
    targetEnd: 0,
    library: false
  };
}

// The photo at `at`, where an image's ! stands, or an invalid embed. An
// image follows CommonMark within one line: ![ALT](DESTINATION), with spaces
// or tabs around the destination, an optional "title", 'title' or (title)
// after it, and the destination in <angle brackets> or plain. Escaped
// brackets may appear in ALT. Only a destination naming a photo, a library
// place or a Diary file, makes it an embed.
export function embedAt(text: number[], at: number): DiaryEmbed {
  const embed = invalidEmbed();
  if (at < 0 || at + 1 >= text.length || text[at] !== 33 || text[at + 1] !== 91) {
    return embed;
  }
  const start = lineStart(text, at);
  const end = lineEnd(text, at);
  if (escaped(text, at, start)) {
    return embed;
  }
  let close = at + 2;
  while (close < end && text[close] !== 93) {
    if (text[close] === 91) {
      return embed;
    }
    if (text[close] === 92 && close + 1 < end) {
      close++;
    }
    close++;
  }
  if (
    close + 1 >= end ||
    text[close + 1] !== 40 ||
    close - (at + 2) > DIARY_EMBED_ALT_MAX
  ) {
    return embed;
  }
  let cursor = skipBlank(text, close + 2, end);
  let destinationStart = cursor;
  let destinationEnd = cursor;
  if (cursor < end && text[cursor] === 60) {
    destinationStart = cursor + 1;
    destinationEnd = destinationStart;
    while (
      destinationEnd < end &&
      text[destinationEnd] !== 62 &&
      text[destinationEnd] !== 60
    ) {
      destinationEnd++;
    }
    if (destinationEnd >= end || text[destinationEnd] !== 62) {
      return embed;
    }
    cursor = destinationEnd + 1;
  } else {
    while (
      cursor < end &&
      text[cursor] > 32 &&
      text[cursor] !== 40 &&
      text[cursor] !== 41
    ) {
      cursor++;
    }
    destinationEnd = cursor;
  }
  let after = skipBlank(text, cursor, end);
  if (
    after > cursor &&
    after < end &&
    (text[after] === 34 || text[after] === 39 || text[after] === 40)
  ) {
    after = titleEnd(text, after, end);
    if (after < 0) {
      return embed;
    }
    after = skipBlank(text, after, end);
  }
  if (after >= end || text[after] !== 41) {
    return embed;
  }
  const destination = sliceBytes(text, destinationStart, destinationEnd);
  let targetStart = destinationStart;
  let library = false;
  if (destination.length > 6 && hasPrefix(destination, "diary:")) {
    targetStart += 6;
    if (!diaryFileNameValid(sliceBytes(text, targetStart, destinationEnd))) {
      return embed;
    }
  } else if (diaryLibraryPathValid(destination)) {
    library = true;
  } else {
    return embed;
  }
  embed.valid = true;
  embed.start = at;
  embed.end = after + 1;
  embed.lineStart = start;
  embed.lineEnd = end;
  embed.altStart = at + 2;
  embed.altEnd = close;
  embed.destinationStart = destinationStart;
  embed.targetStart = targetStart;
  embed.targetEnd = destinationEnd;
  embed.library = library;
  return embed;
}
