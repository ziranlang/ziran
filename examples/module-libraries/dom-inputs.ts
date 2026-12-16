/// <reference lib="dom" />

// Let each caller own the complete root lifecycle on a detached DOM element.
export function container() {
  return document.createElement("div");
}
