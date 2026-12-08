import { service } from "ziran/host";

const scroll = service("scroll");
// Immediate integer-pixel scroll request; rendering stays in the UI event loop.
export function scrollBy(pixels: number): boolean {
  if (
    !(pixels >= -2147483648 && pixels <= 2147483647) ||
    Math.floor(pixels) !== pixels
  ) {
    return false;
  }
  return scroll(String(pixels)) === "true";
}
