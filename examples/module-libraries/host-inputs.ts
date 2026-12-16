// Declare real providers; examples bind and call them through the host SDK.
import { service, valueService } from "ziran";
import { env } from "../../modules/process/command";
import { readFileSync } from "../../modules/process/fs";
import tone from "./fixtures/runtime-tone.wav";

export function declareProviders(): void {
  service("storage");
  valueService("host");
}

export function toneResource(): any {
  return tone;
}

export function toneBytes(): number[] {
  const path = env("ZX_EXAMPLE_TONE");
  if (!path) {
    throw new Error("ZX_EXAMPLE_TONE fixture is required");
  }
  return Array.from(readFileSync(path));
}

export function parse(text: string): any {
  return JSON.parse(text);
}

export function embeddedPath(): string {
  const path = env("ZX_EXAMPLE_EMBEDDED");
  if (!path) {
    throw new Error("ZX_EXAMPLE_EMBEDDED fixture is required");
  }
  return path;
}
