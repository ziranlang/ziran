import { print } from "ziran";
import { data, type Compression } from "../../modules/love/love.ts";

function check(ok: boolean) {
  if (!ok) {
    throw new Error("binary value changed across a ZX call");
  }
}

export function main() {
  // Includes NUL, every high byte, malformed UTF-8 and valid UTF-8 sequences.
  let hex = "";
  const digits = "0123456789abcdef";
  for (let i = 0; i < 256; i++) {
    hex += digits[Math.floor(i / 16)] + digits[i % 16];
  }
  const bytes = data.decode("string", "hex", hex);
  check(data.encode("string", "hex", bytes) === hex);
  const formats: Compression[] = ["gzip", "zlib", "deflate", "lz4"];
  for (const format of formats) {
    const packed = data.compress("string", format, bytes, 6);
    const restored = data.decompress("string", format, packed);
    check(data.encode("string", "hex", restored) === hex);
    const object = data.compress("data", format, bytes, 6);
    check(
      data.encode("string", "hex", data.decompress("string", format, object)) === hex
    );
  }
  check(
    data.encode("string", "hex", data.hash("string", "sha256", bytes)) ===
      "40aff2e9d2d8922e47afd4648e6967497158785fbd1da870e7110266bf944880"
  );

  // Text values retain UTF-16 indexing and equality. Encoding is explicit at
  // the data API; returning bytes must not change the original text value.
  const text = "café😀";
  check(text.length === 6 && text[3] === "é");
  check(text.charCodeAt(4) === 0xd83d && text.charCodeAt(5) === 0xde00);
  check(data.encode("string", "hex", text) === "636166c3a9f09f9880");
  check(text === "café😀" && text.length === 6);
  print("PASS binary values, four codecs, SHA-256 and Unicode text");
}
