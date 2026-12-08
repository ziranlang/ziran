// Optional browser UI provider; no guest or core dependency on the DOM.
export function prepare() {
  return {
    call(request: string) {
      let pixels: unknown;
      try {
        pixels = JSON.parse(request);
      } catch {
        return "false";
      }
      if (
        typeof pixels !== "number" ||
        !Number.isInteger(pixels) ||
        pixels < -2147483648 ||
        pixels > 2147483647
      ) {
        return "false";
      }
      window.scrollBy({ top: pixels, behavior: "instant" });
      return "true";
    },
    dispose() {}
  };
}
