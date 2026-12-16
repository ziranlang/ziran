import {
  beginPaste,
  pasteResult,
  beginText,
  textResult
} from "../../modules/clipboard/api.c";

export function startPaste() {
  return beginPaste();
}

export function pollPaste() {
  return pasteResult();
}

export function startText(text: string | null) {
  return beginText(text);
}

export function pollText() {
  return textResult();
}

export function main() {}
