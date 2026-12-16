import { Buffer } from "../../modules/bytes/buffer.ts";
import { writeFileSync } from "../../modules/process/fs.ts";

export function typedLength(value: string): number {
  return value.length;
}

export function typedUnit(value: string, index: number): number {
  return value.charCodeAt(index);
}

export function explicitLength(value: any): number {
  return String(value).length;
}

export function utf8Hex(value: any): string {
  return Buffer.from(value, "utf8").toString("hex");
}

export function binaryHex(value: any): string {
  return Buffer.from(value, "latin1").toString("hex");
}

export function writeFiles(text: any, binary: any): void {
  writeFileSync("text-boundary.txt", text);
  writeFileSync("binary-boundary.bin", binary, "latin1");
}

export function resolved(): Promise<number> {
  return Promise.resolve(17);
}

export function rejected(): Promise<number> {
  return Promise.reject(23);
}
