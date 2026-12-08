// Byte arrays use ordinary numbers in every ZX host.
export function validBytes(bytes: number[]): boolean {
  for (let i = 0; i < bytes.length; i++) {
    const value = bytes[i];
    if (
      typeof value !== "number" ||
      Math.floor(value) !== value ||
      value < 0 ||
      value > 255
    ) {
      return false;
    }
  }
  return true;
}
