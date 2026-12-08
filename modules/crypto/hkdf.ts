import { validBytes } from "../bytes/array";
import { hmacSha256 } from "./hmac";

// RFC 5869 extract and expand. All buffers belong to the caller; no host binds.
export function hkdfSha256(
  inputKey: number[],
  salt: number[],
  info: number[],
  length: number
): number[] | undefined {
  if (
    !validBytes(inputKey) ||
    !validBytes(salt) ||
    !validBytes(info) ||
    Math.floor(length) !== length ||
    length < 0 ||
    length > 8160
  ) {
    return undefined;
  }
  const extracted = hmacSha256(salt, inputKey);
  if (extracted === undefined) {
    return undefined;
  }
  const output: number[] = [];
  let previous: number[] = [];
  for (let block = 1; output.length < length; block++) {
    const message: number[] = [];
    for (let i = 0; i < previous.length; i++) {
      message.push(previous[i]);
    }
    for (let i = 0; i < info.length; i++) {
      message.push(info[i]);
    }
    message.push(block);
    const expanded = hmacSha256(extracted, message);
    if (expanded === undefined) {
      return undefined;
    }
    previous = expanded;
    for (let i = 0; i < expanded.length && output.length < length; i++) {
      output.push(expanded[i]);
    }
  }
  return output;
}
