// The portable executor handles complete chunks so writes into a shorter
// destination can report the exact input prefix consumed, including whitespace.
type Alphabet = "base64" | "base64url";
type DecodeOptions = {
  alphabet?: Alphabet;
  lastChunkHandling?: "strict" | "loose" | "stop-before-partial";
};

function alphabet(value: Alphabet = "base64") {
  if (value !== "base64" && value !== "base64url") {
    throw TypeError("invalid base64 alphabet");
  }
  return (
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789" +
    (value === "base64" ? "+/" : "-_")
  );
}

export function encodeBytes(
  bytes: Uint8Array,
  hex: boolean,
  options: { alphabet?: Alphabet; omitPadding?: boolean } = {}
) {
  if (hex) {
    let result = "";
    for (const byte of bytes) {
      result += byte.toString(16).padStart(2, "0");
    }
    return result;
  }
  const digits = alphabet(options.alphabet);
  let result = "",
    accumulator = 0,
    bits = 0;
  for (const byte of bytes) {
    accumulator = (accumulator << 8) | byte;
    bits += 8;
    while (bits >= 6) {
      bits -= 6;
      result += digits[(accumulator >>> bits) & 63];
    }
  }
  if (bits) {
    result += digits[(accumulator << (6 - bits)) & 63];
  }
  return options.omitPadding
    ? result
    : result.padEnd(Math.ceil(result.length / 4) * 4, "=");
}

export function decodeBytes(
  text: string,
  hex: boolean,
  options: DecodeOptions = {},
  dest?: Uint8Array
) {
  if (typeof text !== "string") {
    throw TypeError("expected an encoded string");
  }
  const data =
    dest ??
    new Uint8Array(
      hex ? Math.floor(text.length / 2) : Math.ceil((text.length * 3) / 4)
    );
  let read = 0,
    written = 0;
  if (hex) {
    if (text.length % 2) {
      throw SyntaxError("hex input must contain whole bytes");
    }
    while (read < text.length && written < data.length) {
      const pair = text.slice(read, read + 2);
      if (!/^[a-fA-F0-9]{2}$/.test(pair)) {
        throw SyntaxError("invalid hex pair");
      }
      data[written++] = Number.parseInt(pair, 16);
      read += 2;
    }
  } else {
    const digits = alphabet(options.alphabet);
    const mode = options.lastChunkHandling ?? "loose";
    if (!["strict", "loose", "stop-before-partial"].includes(mode)) {
      throw TypeError("invalid last chunk handling");
    }
    let i = 0;
    function skipSpace() {
      while (i < text.length && /[ \r\n\t\f]/.test(text[i])) {
        i++;
      }
    }
    chunks: while (written < data.length) {
      let group = 0,
        used = 0;
      while (used < 4) {
        skipSpace();
        if (i === text.length || text[i] === "=") {
          break;
        }
        if (used >= 2 && data.length - written < used) {
          break chunks;
        }
        const value = digits.indexOf(text[i++]);
        if (value < 0) {
          throw SyntaxError("invalid base64 character");
        }
        group = (group << 6) | value;
        used++;
      }
      if (used < 4) {
        if (i === text.length) {
          if (!used) {
            read = i;
            break;
          }
          if (mode === "stop-before-partial") {
            break;
          }
          if (mode === "strict" || used < 2) {
            throw SyntaxError("incomplete base64 chunk");
          }
        } else {
          if (used < 2) {
            throw SyntaxError("invalid base64 padding");
          }
          i++;
          skipSpace();
          if (used === 2) {
            if (i === text.length && mode === "stop-before-partial") {
              break;
            }
            if (text[i++] !== "=") {
              throw SyntaxError("missing base64 padding");
            }
            skipSpace();
          }
          if (
            i !== text.length ||
            (mode === "strict" && group & (used === 2 ? 15 : 3))
          ) {
            throw SyntaxError("invalid final base64 chunk");
          }
        }
      }
      group <<= 6 * (4 - used);
      for (let j = 0; j < used - 1; j++) {
        data[written++] = group >>> (16 - 8 * j);
      }
      read = i;
    }
  }
  return dest ? { read, written } : data.slice(0, written);
}
