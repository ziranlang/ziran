import { encodeHex, isHex } from "../../../modules/bytes/hex";
import { entityChunkBytes, entityChunkKey } from "../../../modules/mesh/entity";
import type { RemoteWrite } from "../../../modules/sync/inbox";
import { decodeUtf8, encodeUtf8 } from "../../../modules/text/utf8";
import { diaryChunkPrefix, diaryFilePrefix } from "./changes";
import {
  DIARY_EMBED_NAME_MAX,
  diaryFileNameValid,
  diaryLibraryPathValid,
  lowerHex64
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

export interface PhotoDownload {
  hash: string;
  type: string;
  size: number;
  app: "inbe" | "entity";
  // Both released formats use a zero nonce and a 16-byte authentication tag.
  chunks: { address: string; size: number; key: string; aad: string }[];
  // The consumer verifies the full content hash after streaming the parts.
  replica?: { count: number; part: (index: number) => string | undefined };
}

export interface PhotoRecords {
  files: Record<string, string>;
  entity: (hash: string) => RemoteWrite | undefined;
  legacy: (hash: string) => string | undefined;
}

const diaryFileLimit = 16777216;
const diaryChunkBytes = 1024;
const unknownImageType = "application/octet-stream";
const entityContentLimit = 8 * entityChunkBytes;
const tagBytes = 16;
const photoKind = "photos";

function field(bytes: number[], at: number, name: string): number {
  return fieldAt(bytes, at, encodeUtf8(name));
}

function recordBytes(text: string): number[] {
  const bytes = encodeUtf8(text);
  const at = space(bytes, 0);
  const end = valueEnd(bytes, at, 0);
  return bytes[at] === 123 && end > at && space(bytes, end) === bytes.length
    ? bytes
    : [];
}

function hexField(bytes: number[], at: number, name: string): string {
  const hex = readStringBytes(bytes, field(bytes, at, name), 64);
  return hex !== undefined && lowerHex64(hex) ? (decodeUtf8(hex) ?? "") : "";
}

function sizeAt(bytes: number[], at: number, limit: number): number {
  const size = readNumber(bytes, at);
  return size.valid &&
    size.value >= 1 &&
    size.value <= limit &&
    size.value === Math.floor(size.value)
    ? size.value
    : 0;
}

function typeAt(bytes: number[], at: number): string {
  const type = readStringBytes(bytes, field(bytes, at, "type"), 63);
  return type === undefined ? "" : (decodeUtf8(type) ?? "");
}

function legacyMime(format: string): string {
  if (format === "jpg") {
    return "image/jpeg";
  }
  return format === "avif" || format === "png" || format === "gif" || format === "webp"
    ? "image/" + format
    : "";
}

// EntityPhotoContent and EntityPreviewContent in Breeze's entity_photos.zi.
// The root record owns the photo even before it names uploaded chunks.
function entityDownload(
  hash: string,
  row: RemoteWrite,
  preview: boolean,
  secret: number[]
): PhotoDownload | undefined {
  if (row.id !== hash || row.deleted_at !== 0) {
    return undefined;
  }
  const bytes = recordBytes(row.document);
  const trashed = field(bytes, 0, "trashed");
  if (
    hexField(bytes, 0, "hash") !== hash ||
    sizeAt(bytes, field(bytes, 0, "size"), entityContentLimit) === 0 ||
    (trashed >= 0 && bytes[trashed] === 116) // true
  ) {
    return undefined;
  }
  const previewAt = preview ? field(bytes, 0, "preview") : -1;
  // In the released Diary, a photo without a preview uses its original.
  const at = previewAt < 0 ? 0 : previewAt;
  const contentHash = hexField(bytes, at, "hash");
  const size = sizeAt(bytes, field(bytes, at, "size"), entityContentLimit);
  const type = typeAt(bytes, at);
  if (
    !contentHash ||
    !size ||
    (type !== "image/jpeg" &&
      type !== "image/png" &&
      type !== "image/avif" &&
      type !== "image/gif" &&
      type !== "image/webp")
  ) {
    return undefined;
  }
  const blobs = field(bytes, at, "blobs");
  const count = arrayCount(bytes, blobs);
  if (count !== Math.ceil(size / entityChunkBytes)) {
    return undefined;
  }
  const plan: PhotoDownload = {
    hash: contentHash,
    type,
    size,
    app: "entity",
    chunks: []
  };
  for (let index = 0; index < count; index++) {
    const chunk = elementAt(bytes, blobs, index);
    const address = hexField(bytes, chunk, "address");
    const sealed =
      Math.min(entityChunkBytes, size - index * entityChunkBytes) + tagBytes;
    if (!address || sizeAt(bytes, field(bytes, chunk, "size"), sealed) !== sealed) {
      return undefined;
    }
    const key = entityChunkKey(secret, photoKind, contentHash, index);
    if (key === undefined) {
      return undefined;
    }
    const keyHex = encodeHex(key);
    for (let i = 0; i < key.length; i++) {
      key[i] = 0;
    }
    plan.chunks.push({
      address,
      size: sealed,
      key: keyHex,
      aad: "daochi-entity-v1/blob/" + photoKind + "/" + index
    });
  }
  return plan;
}

// DiaryMediaParse and DiaryBlobOpen in Breeze's diary_records.zi.
function legacyDownload(
  bytes: number[],
  hash: string,
  size: number,
  type: string
): PhotoDownload | undefined {
  if (
    !size ||
    !type ||
    field(bytes, 0, "count") >= 0 ||
    hexField(bytes, 0, "photo") === hash
  ) {
    return undefined;
  }
  const address = hexField(bytes, 0, "blob");
  const key = hexField(bytes, 0, "key");
  if (!address || !key) {
    return undefined;
  }
  return {
    hash,
    type,
    size,
    app: "inbe",
    chunks: [{ address, size: size + tagBytes, key, aad: "inbe.diary.blob.v1" }]
  };
}

// DiaryRecordRead accepts both hex cases. Only normalize a requested part
// so the stored replica can be streamed without assembling it here.
function replicaHex(value: string | undefined, length: number): string | undefined {
  if (value === undefined || !isHex(value, length)) {
    return undefined;
  }
  let result = "";
  let start = 0;
  for (let at = 0; at < value.length; at++) {
    const code = value.charCodeAt(at);
    if (code >= 65 && code <= 70) {
      result += value.slice(start, at) + String.fromCharCode(code + 32);
      start = at + 1;
    }
  }
  return start === 0 ? value : result + value.slice(start);
}

function replicaDownload(
  files: Record<string, string>,
  hash: string,
  size: number,
  count: number
): PhotoDownload {
  const prefix = diaryChunkPrefix + hash + ".";
  function part(index: number): string | undefined {
    if (index < 0 || index >= count || index !== Math.floor(index)) {
      return undefined;
    }
    const bytes = Math.min(diaryChunkBytes, size - index * diaryChunkBytes);
    return replicaHex(files[prefix + index], bytes * 2);
  }
  return {
    hash,
    type: unknownImageType,
    size,
    app: "inbe",
    chunks: [],
    replica: { count, part }
  };
}

export function resolvePhotoDownload(
  destination: string,
  preview: boolean,
  records: PhotoRecords,
  secret: number[]
): PhotoDownload | undefined {
  if (destination.length > 6 + DIARY_EMBED_NAME_MAX || secret.length === 0) {
    return undefined;
  }
  if (destination.slice(0, 6) === "diary:") {
    const name = destination.slice(6);
    if (!diaryFileNameValid(encodeUtf8(name)) || name.slice(-5) === ".json") {
      return undefined;
    }
    const bytes = recordBytes(records.files[diaryFilePrefix + name] ?? "");
    const hash = hexField(bytes, 0, "hash");
    const size = sizeAt(bytes, field(bytes, 0, "size"), diaryFileLimit);
    if (!hash || !size) {
      return undefined;
    }
    const countAt = field(bytes, 0, "count");
    const count = sizeAt(bytes, countAt, diaryFileLimit / diaryChunkBytes);
    if (countAt >= 0 && count !== Math.ceil(size / diaryChunkBytes)) {
      return undefined;
    }
    // Keep a migrated file tied to its Entity photo, including deleted ones.
    // Old chunked entries can also point to a photo after migration.
    const row = records.entity(hash);
    if (row !== undefined) {
      return entityDownload(hash, row, preview, secret);
    }
    // Named Diary entries carry no MIME. The original identified it from
    // the opened file's bytes.
    if (count > 0) {
      return hexField(bytes, 0, "photo") === hash
        ? undefined
        : replicaDownload(records.files, hash, size, count);
    }
    return legacyDownload(bytes, hash, size, unknownImageType);
  }
  if (!diaryLibraryPathValid(encodeUtf8(destination))) {
    return undefined;
  }
  const hash = destination.slice(18, 82);
  const row = records.entity(hash);
  if (row !== undefined) {
    return entityDownload(hash, row, preview, secret);
  }
  const bytes = recordBytes(records.legacy(hash) ?? "");
  const trashed = readNumber(bytes, field(bytes, 0, "trashed"));
  const day = readStringBytes(bytes, field(bytes, 0, "day"), 10);
  if (
    hexField(bytes, 0, "hash") !== hash ||
    day === undefined ||
    day.length !== 10 ||
    (trashed.valid && trashed.value !== 0)
  ) {
    return undefined;
  }
  const size = sizeAt(bytes, field(bytes, 0, "size"), diaryFileLimit);
  return legacyDownload(bytes, hash, size, legacyMime(typeAt(bytes, 0)));
}
