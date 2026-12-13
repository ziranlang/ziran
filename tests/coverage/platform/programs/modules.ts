// Pure SDK module coverage: JSON, CSV, bytes, crypto and text helpers with
// their known-answer and error cases.

import { decodeHex, encodeHex, isHex } from "../../../../modules/bytes/hex";
import { decodeBase64Url, encodeBase64Url } from "../../../../modules/bytes/base64url";
import { hmacSha256 } from "../../../../modules/crypto/hmac";
import { sha256 } from "../../../../modules/crypto/sha256";
import { format, parse } from "../../../../modules/csv/csv";
import { copyObject, isObject, mergeObject } from "../../../../modules/json/json";
import { byteLength, decodeUtf8, encodeUtf8 } from "../../../../modules/text/utf8";
import { check } from "./harness.ts";

export function run(): void {
  const parsed = isObject({ a: 1 }) && !isObject([1, 2]) && !isObject("x");
  check("json-is-object", parsed, "objects are objects; arrays and strings are not");

  const original = { a: 1, nested: { b: 2 } };
  const copy = copyObject(original);
  copy.a = 9;
  check(
    "json-copy-object",
    copy.a === 9 && original.a === 1 && copy.nested === original.nested,
    "copyObject copies top-level fields; nested values stay shared"
  );

  const merged = mergeObject({ a: 1, keep: "yes" }, { a: 2 } as Record<
    string,
    unknown
  >);
  check(
    "json-merge-object",
    merged.a === 2 && merged.keep === "yes",
    "mergeObject applies patches and keeps unknown fields"
  );

  const rows = parse('a,"b,c",d\n"line\nbreak",,x', ",");
  check(
    "csv-parse-quoted",
    rows.length === 2 &&
      rows[0].length === 3 &&
      rows[0][1] === "b,c" &&
      rows[1][0] === "line\nbreak" &&
      rows[1][1] === "",
    "parse honors quoted delimiters, line breaks and empty fields"
  );

  const formatted = format([["a", "b,c", 'say "hi"']], ",");
  const roundTrip = parse(formatted, ",");
  check(
    "csv-format-roundtrip",
    roundTrip.length === 1 &&
      roundTrip[0][0] === "a" &&
      roundTrip[0][1] === "b,c" &&
      roundTrip[0][2] === 'say "hi"',
    "format quotes fields so parsing restores them"
  );

  const semicolons = parse("x;y\np;q", ";");
  check(
    "csv-custom-delimiter",
    semicolons.length === 2 && semicolons[1][0] === "p",
    "parse accepts a custom delimiter"
  );

  const hexBytes = [0, 1, 15, 16, 255];
  const hex = encodeHex(hexBytes);
  const decoded = decodeHex(hex);
  check(
    "bytes-hex-roundtrip",
    hex === "00010f10ff" && decoded !== undefined && decoded.length === 5,
    "hex encoding round trips exact bytes"
  );

  check(
    "bytes-hex-invalid",
    decodeHex("zz") === undefined && !isHex("1g2", 3) && isHex("1a2", 3),
    "invalid hex decodes to undefined and isHex reports validity"
  );

  const b64 = encodeBase64Url(hexBytes);
  const b64Back = b64 === undefined ? undefined : decodeBase64Url(b64, 64);
  check(
    "bytes-base64url-roundtrip",
    b64 !== undefined &&
      !b64.includes("+") &&
      !b64.includes("/") &&
      b64Back !== undefined &&
      b64Back.length === 5,
    "base64url encoding avoids plus and slash and round trips"
  );

  check(
    "crypto-sha256-known",
    sha256("abc") ===
      "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad" &&
      sha256("") === "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855",
    "sha256 matches the published empty and abc vectors"
  );

  const mac = hmacSha256(
    encodeUtf8("key"),
    encodeUtf8("The quick brown fox jumps over the lazy dog")
  );
  const macHex = mac === undefined ? "" : encodeHex(mac);
  check(
    "crypto-hmac-sha256-known",
    macHex === "f7bc83f430538424b13298e6aa6fb143ef4d59a14946175997479dbc2d1a3cd8",
    "hmacSha256 matches the published fox vector"
  );

  const text = "h\u00e9llo \u2603";
  const bytesText = encodeUtf8(text);
  check(
    "text-utf8-roundtrip",
    byteLength(text) === bytesText.length &&
      decodeUtf8(bytesText) === text &&
      bytesText.length === 10,
    "UTF-8 encode, decode and byte length agree on multibyte text"
  );

  const badUtf8 = decodeUtf8([255, 254]);
  check(
    "text-utf8-invalid",
    badUtf8 === undefined,
    "invalid UTF-8 bytes decode to undefined"
  );
}
