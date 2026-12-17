import { read } from "../../../modules/json/reader.c";
import { isObject, mergeObject } from "../../../modules/json/json.ts";

export const Json = {
  read,
  readExactNumbers(text: string) {
    return read(text, { onNumber: (raw) => raw });
  },
  isObject,
  mergeObject
};
