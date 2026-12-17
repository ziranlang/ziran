import { print } from "ziran";
import { parseDocument, renderHtml } from "../../../modules/text/markdown_format";

export function main() {
  const document = parseDocument("# Notes\n\nHello **world**.");
  print(document.children[0].kind);
  print(renderHtml(document).trim());
}
