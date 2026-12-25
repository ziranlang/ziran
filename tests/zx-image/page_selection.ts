import { print } from "ziran";

export function main() {
  const host = document.createElement("div");
  document.body.append(host);
  host.textContent = "a😀b";
  const text = host.firstChild;
  const range = document.createRange();
  range.setStart(text, 1);
  range.setEnd(text, 3);
  const selection = document.getSelection();
  if (!selection) {
    throw new Error("Missing document selection");
  }
  selection.addRange(range);
  print(selection === window.getSelection() && selection === getSelection());
  print(selection.getRangeAt(0) === range);
  print(selection.toString());
  range.collapse(false);
  print(selection.isCollapsed);
  print(selection.anchorOffset);
  selection.removeAllRanges();
  print(selection.rangeCount);
}
