// A fixed shell mounts the driver's length-prefixed asset archive before ZX
// initialization. Each instance gets its own writable Emscripten filesystem.
type AssetFS = {
  mkdirTree(path: string): void;
  writeFile(path: string, data: Uint8Array): void;
};

export async function withAssets<T, U extends { FS: AssetFS }>(
  factory: (options: T) => Promise<U>,
  expected: string
) {
  const response = await fetch(new URL("./assets.bin", import.meta.url));
  if (!response.ok) {
    throw Error(`Cannot load ZX assets (${response.status})`);
  }
  const bytes = new Uint8Array(await response.arrayBuffer());
  const digest = new Uint8Array(await crypto.subtle.digest("SHA-256", bytes));
  if (
    Array.from(digest, (n) => n.toString(16).padStart(2, "0")).join("") !== expected
  ) {
    throw Error("ZX asset checksum mismatch");
  }
  let cursor = 0;
  function chunk() {
    let size = 0;
    for (let shift = 0; shift <= 28 && cursor < bytes.length; shift += 7) {
      const b = bytes[cursor++];
      size += (b & 127) * 2 ** shift;
      if (b < 128 && size <= bytes.length - cursor) {
        const start = cursor;
        cursor += size;
        return bytes.subarray(start, cursor);
      }
      if (b < 128) {
        break;
      }
    }
    throw Error("Invalid ZX asset length");
  }
  const decoder = new TextDecoder("utf-8", { fatal: true, ignoreBOM: true });
  if (decoder.decode(chunk()) !== "zx-assets-v1") {
    throw Error("Unknown ZX asset archive");
  }
  const entries: { path: string; data: Uint8Array | undefined }[] = [];
  while (cursor < bytes.length) {
    const name = decoder.decode(chunk());
    const directory = name.endsWith("/");
    const relative = directory ? name.slice(0, -1) : name;
    if (
      relative.includes("\\") ||
      relative.includes("\0") ||
      relative.split("/").some((part) => !part || part === "." || part === "..")
    ) {
      throw Error("Invalid ZX asset path");
    }
    entries.push({ path: "/app/" + relative, data: directory ? undefined : chunk() });
  }
  return async (options: T) => {
    const engine = await factory(options);
    engine.FS.mkdirTree("/app");
    for (const { path, data } of entries) {
      if (data) {
        engine.FS.writeFile(path, data);
      } else {
        engine.FS.mkdirTree(path);
      }
    }
    return engine;
  };
}
