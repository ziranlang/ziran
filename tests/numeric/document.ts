/// <reference lib="dom" />
// Computed styles and Temporal totals read the same in every display locale.
import { print } from "ziran";
import { set_number_locale } from "./locale_call.c";

function observe(): string {
  const node = document.createElement("div");
  node.setAttribute(
    "style",
    "color:rgba(10,20,30,0.5);font-size:12.5px;width:2.5e1px;line-height:1.5;" +
      "transform:translate(1.5px,2.5px) scale(0.5);opacity:.25"
  );
  document.body.appendChild(node);
  const style = getComputedStyle(node);
  return [
    style.color,
    style.fontSize,
    style.width,
    style.lineHeight,
    style.transform,
    style.opacity,
    Temporal.Duration.from({ minutes: 90 }).total("hours"),
    (1234.5).toFixed(2),
    parseFloat("1.5e1px")
  ].join(" | ");
}

export function main() {
  const wanted = observe();
  const found = ["de_DE.UTF-8", "es_ES.UTF-8", "es_PY.UTF-8", "fr_FR.UTF-8"].find(
    (name) => set_number_locale(name) === name
  );
  if (!found) {
    throw new Error("this test needs an installed locale with a decimal comma");
  }
  const got = observe();
  print("C: " + wanted);
  if (got !== wanted) {
    throw new Error(`${found}: ${got}`);
  }
  print("PASS the same under " + found);
}
