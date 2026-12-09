import { parseJson } from "ziran";
import { isObject } from "../../../modules/json/json";
import {
  entityRecordEnvelope,
  entityRecordKey,
  entityRecordKeyId,
  entityRecordNonceText,
  entityRecordPlainMaximum
} from "../../../modules/mesh/entity";
import { openRecordV1 } from "../../../modules/mesh/record";
import type { RemoteWrite } from "../../../modules/sync/inbox";
import { byteLength, decodeUtf8 } from "../../../modules/text/utf8";
import { dayOrdinal } from "../../../modules/time/calendar";
import { parseRfc3339 } from "../../../modules/time/rfc3339";
import { resolvePhotoDownload } from "./attachments";
import type { PhotoDownload, PhotoRecords } from "./attachments";

export const photoCollection = "private.entity.v1.photos";
export const mediaCollection = "private.inbe.v1.media";
export const legacyPhotoPrefix = "cell.media.";
const schema = "entity.photo.v1";
const entitySizeLimit = 67108864;
const legacySizeLimit = 16777216;

export function photoHash(value: unknown): value is string {
  if (typeof value !== "string" || value.length !== 64) {
    return false;
  }
  for (let i = 0; i < value.length; i++) {
    const code = value.charCodeAt(i);
    if (!((code >= 48 && code <= 57) || (code >= 97 && code <= 102))) {
      return false;
    }
  }
  return true;
}

function positiveSize(value: unknown, limit: number): boolean {
  return (
    typeof value === "number" &&
    Math.floor(value) === value &&
    value > 0 &&
    value <= limit
  );
}

function knownType(type: unknown): boolean {
  return (
    type === "image/avif" ||
    type === "image/png" ||
    type === "image/jpeg" ||
    type === "image/gif" ||
    type === "image/webp"
  );
}

function captureDay(day: unknown, seconds: unknown): boolean {
  if (
    typeof day === "string" &&
    day.length === 10 &&
    day.charAt(4) === "-" &&
    day.charAt(7) === "-"
  ) {
    const digits = day.slice(0, 4) + day.slice(5, 7) + day.slice(8);
    let valid = true;
    for (let i = 0; i < digits.length; i++) {
      const digit = digits.charCodeAt(i);
      valid = valid && digit >= 48 && digit <= 57;
    }
    if (valid) {
      return true;
    }
  }
  return (
    typeof seconds === "number" &&
    Math.floor(seconds / 86400) >= dayOrdinal(10000101) &&
    Math.floor(seconds / 86400) <= dayOrdinal(99991231)
  );
}

// The Entity record owns the photo as soon as it is present, including a
// permanent deletion. The old media collection remains the owner of photos
// that have not moved to Entity.
export function photoAvailable(
  hash: string,
  entity: RemoteWrite | undefined,
  legacy: string | undefined
): boolean {
  if (!photoHash(hash)) {
    return false;
  }
  if (entity !== undefined) {
    if (entity.deleted_at > 0) {
      return false;
    }
    const parsed = parseJson(entity.document);
    if (!parsed.ok || !isObject(parsed.value)) {
      return false;
    }
    const photo = parsed.value;
    return (
      photo.hash === hash &&
      positiveSize(photo.size, entitySizeLimit) &&
      knownType(photo.type) &&
      captureDay(photo.day, photo.taken_at) &&
      photo.trashed !== true
    );
  }
  if (legacy === undefined) {
    return false;
  }
  const parsed = parseJson(legacy);
  if (!parsed.ok || !isObject(parsed.value)) {
    return false;
  }
  const photo = parsed.value;
  return (
    photo.hash === hash &&
    photo.count === undefined &&
    positiveSize(photo.size, legacySizeLimit) &&
    typeof photo.type === "string" &&
    photo.type.length > 0 &&
    byteLength(photo.type) < 8 &&
    typeof photo.day === "string" &&
    byteLength(photo.day) === 10 &&
    (typeof photo.trashed !== "number" || photo.trashed === 0) &&
    (photo.blob === undefined || (photoHash(photo.blob) && photoHash(photo.key)))
  );
}

export function bindPhotoReader(account: string, secret: number[]) {
  let key = entityRecordKey(secret, "photos");
  let downloadSecret: number[] = [];
  if (key !== undefined) {
    for (let i = 0; i < secret.length; i++) {
      downloadSecret.push(secret[i]);
    }
  }
  function release() {
    if (key !== undefined) {
      for (let i = 0; i < key.length; i++) {
        key[i] = 0;
      }
    }
    key = undefined;
    for (let i = 0; i < downloadSecret.length; i++) {
      downloadSecret[i] = 0;
    }
    downloadSecret = [];
  }
  function download(
    destination: string,
    preview: boolean,
    records: PhotoRecords
  ): PhotoDownload | undefined {
    return resolvePhotoDownload(destination, preview, records, downloadSecret);
  }
  function open(value: Record<string, unknown>): RemoteWrite | undefined {
    if (
      key === undefined ||
      value.collection !== photoCollection ||
      !photoHash(value.id) ||
      value.key_id !== entityRecordKeyId ||
      typeof value.updated_at !== "string"
    ) {
      return undefined;
    }
    const stamp = parseRfc3339(value.updated_at);
    const deleted = value.deleted_at === undefined ? 0 : value.deleted_at;
    if (
      !(stamp > 0 && stamp <= 253402300799999) ||
      typeof deleted !== "number" ||
      Math.floor(deleted) !== deleted ||
      deleted < 0 ||
      deleted > 253402300799
    ) {
      return undefined;
    }
    const row: RemoteWrite = {
      collection: photoCollection,
      id: value.id,
      updated_at: stamp,
      deleted_at: deleted,
      document: ""
    };
    if (deleted !== 0) {
      return value.ciphertext === undefined || value.ciphertext === ""
        ? row
        : undefined;
    }
    if (typeof value.ciphertext !== "string" || typeof value.nonce !== "string") {
      return undefined;
    }
    const bytes = entityRecordEnvelope(value.ciphertext);
    const envelope = bytes === undefined ? undefined : decodeUtf8(bytes);
    const opened =
      envelope === undefined
        ? undefined
        : openRecordV1(
            {
              account_id: account,
              app_id: "entity",
              collection: photoCollection,
              id: row.id,
              schema
            },
            key,
            envelope
          );
    if (
      opened === undefined ||
      opened.key_id !== entityRecordKeyId ||
      opened.plaintext.length > entityRecordPlainMaximum ||
      entityRecordNonceText(opened.nonce) !== value.nonce
    ) {
      return undefined;
    }
    const text = decodeUtf8(opened.plaintext);
    if (text === undefined) {
      return undefined;
    }
    const parsed = parseJson(text);
    if (
      !parsed.ok ||
      !isObject(parsed.value) ||
      parsed.value.hash !== row.id ||
      !positiveSize(parsed.value.size, entitySizeLimit)
    ) {
      return undefined;
    }
    row.document = text;
    return row;
  }
  return { open, download, release };
}
