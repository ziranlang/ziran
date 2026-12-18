import { read } from "ziran/json/reader.c";
import { isObject, mergeObject } from "ziran/json/json.ts";

export const Json = {
  read,
  readExactNumbers(text: string) {
    return read(text, { onNumber: (raw: string) => raw });
  },
  isObject,
  mergeObject
};
