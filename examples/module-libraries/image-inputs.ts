// Real resources and controlled host inputs shared by the six image examples.
import avif from "./fixtures/qr.avif";
import { env } from "../../modules/process/command.ts";
import { sleep } from "../../modules/process/process.ts";
import {
  beginImage,
  appendRecordImage,
  finishImage,
  cancelImage
} from "../../modules/graphics/image.ts";

export function avifResource(): any {
  return avif;
}

export function parse(text: string | undefined): any {
  if (text === undefined) {
    throw new Error("image provider returned no response");
  }
  return JSON.parse(text);
}

export function stringify(value: any): string {
  return JSON.stringify(value);
}

export function folderLocation(): string {
  const path = env("ZX_EXAMPLE_IMAGE_FOLDER");
  if (!path) {
    throw new Error("ZX_EXAMPLE_IMAGE_FOLDER fixture is required");
  }
  return path;
}

export function waitFolder(request: any, id: number): any {
  for (let attempt = 0; attempt < 500; attempt++) {
    const result = JSON.parse(request(JSON.stringify({ op: "poll", image: id })));
    if (result.state !== "pending") {
      return result;
    }
    sleep(10);
  }
  throw new Error("image folder fixture did not finish loading");
}

export function qrImage(hex: string, size: number, hash: string): any {
  const image = beginImage("image/png", size, hash, "record", 0);
  if (!image || !appendRecordImage(image, hex) || !finishImage(image)) {
    throw new Error("real QR image input could not be prepared");
  }
  return image;
}

export function releaseImage(image: any): void {
  cancelImage(image);
}
