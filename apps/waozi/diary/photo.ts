import type { ImageHandle } from "ziran";
import {
  appendImage,
  appendRecordImage,
  beginChunk,
  beginImage,
  cancelImage,
  finishImage,
  pollImage
} from "../../../modules/graphics/image";
import { cancel, pollBytes, readBytes, startBytes } from "../../../modules/http/text";
import type { BoundSession } from "../../../modules/mesh/login";
import type { PhotoDownload } from "./attachments";

export type PhotoState = "fetching" | "decoding" | "ready" | "failed";

export interface DiaryPhoto {
  frame: () => boolean;
  status: () => PhotoState;
  source: () => ImageHandle | undefined;
  close: () => void;
}

export function startDiaryPhoto(
  plan: PhotoDownload,
  access: () => BoundSession | undefined,
  current: () => boolean,
  edge = 0
): DiaryPhoto | undefined {
  const initial = access();
  const replica = plan.replica;
  if (
    !current() ||
    (replica === undefined && (initial === undefined || !plan.chunks.length))
  ) {
    return undefined;
  }
  const image = beginImage(
    plan.type,
    plan.size,
    plan.hash,
    replica === undefined ? "sealed" : "record",
    edge
  );
  if (image === undefined) {
    return undefined;
  }
  const target = image;
  const account = initial === undefined ? "" : initial.accountId;
  const origin = initial === undefined ? "" : initial.origin;
  let state: PhotoState = "fetching";
  let index = 0,
    transfer = 0,
    size = 0,
    receiving = false;

  function close() {
    if (transfer) {
      cancel(transfer);
      transfer = 0;
    }
    cancelImage(target);
    state = "failed";
  }

  function failed(): boolean {
    close();
    return true;
  }

  function finish(): boolean {
    if (!finishImage(target)) {
      return failed();
    }
    state = "decoding";
    return true;
  }

  function frame(): boolean {
    if (state === "failed") {
      return false;
    }
    if (!current()) {
      return failed();
    }
    const active = access();
    if (
      replica === undefined &&
      (active === undefined || active.origin !== origin || active.accountId !== account)
    ) {
      return failed();
    }
    if (state === "decoding") {
      const status = pollImage(target);
      if (status === "pending") {
        return false;
      }
      if (status === "failed") {
        return failed();
      }
      state = "ready";
      return true;
    }
    if (state !== "fetching") {
      return false;
    }
    if (replica !== undefined) {
      for (let part = 0; part < 32 && index < replica.count; part++) {
        const bytes = replica.part(index++);
        if (bytes === undefined || !appendRecordImage(target, bytes)) {
          return failed();
        }
      }
      return index === replica.count ? finish() : false;
    }
    if (active === undefined) {
      return failed();
    }
    const chunk = plan.chunks[index];
    if (transfer === 0) {
      const request = startBytes({
        url: origin + "/api/v1/blobs/" + plan.app + "/" + chunk.address,
        headers: [
          { name: "Authorization", value: "Bearer " + active.value.token },
          { name: "Accept", value: "application/octet-stream" }
        ],
        timeout: 45000,
        maxBytes: chunk.size
      });
      if (request.state !== "started") {
        return failed();
      }
      transfer = request.id;
      return false;
    }
    if (!receiving) {
      const reply = pollBytes(transfer);
      if (reply.state === "pending") {
        return false;
      }
      if (
        reply.state !== "bytes" ||
        reply.status !== 200 ||
        reply.length !== chunk.size ||
        !beginChunk(target, chunk)
      ) {
        return failed();
      }
      receiving = true;
    }
    for (let part = 0; part < 4; part++) {
      const reply = readBytes(transfer);
      if (
        reply.state !== "chunk" ||
        reply.bytes.length > chunk.size - size ||
        !appendImage(target, reply.bytes)
      ) {
        return failed();
      }
      size += reply.bytes.length;
      if (reply.last) {
        if (size !== chunk.size) {
          return failed();
        }
        index++;
        transfer = size = 0;
        receiving = false;
        if (index === plan.chunks.length) {
          return finish();
        }
        break;
      }
    }
    return false;
  }

  function source(): ImageHandle | undefined {
    return state === "decoding" || state === "ready" ? target : undefined;
  }

  return { frame, status: () => state, source, close };
}
