import { print } from "ziran";

export function main() {
  const base = Object.getPrototypeOf(Range.prototype);
  if (
    base !== Object.getPrototypeOf(StaticRange.prototype) ||
    Object.getPrototypeOf(base) !== AbstractRange.prototype ||
    !(new Range() instanceof AbstractRange)
  ) {
    throw Error("NodeRange inheritance");
  }
  const root = document.createElement("div");
  const a = document.createTextNode("a😀"),
    b = document.createTextNode("xyz");
  root.appendChild(a);
  root.appendChild(b);
  document.body.appendChild(root);
  const s = document.getSelection()!;
  s.collapse(b, 0);
  s.modify("extend", "forward", "character");
  if (s.focusOffset !== 1 || s.toString() !== "x") {
    throw Error("extend");
  }
  s.modify("move", "backward", "character");
  if (!s.isCollapsed || s.focusOffset !== 0) {
    throw Error("collapse");
  }
  s.modify("extend", "backward", "character");
  if (s.focusNode !== a || s.focusOffset !== 1 || s.toString() !== "😀") {
    throw Error("surrogate pair");
  }
  s.collapse(b, 0);
  s.modify("extend", "forward", "word");
  if (s.toString() !== "xyz") {
    throw Error("word");
  }
  print("selection passed");
}
