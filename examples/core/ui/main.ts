import { print } from "ziran";
import { gridRows } from "../../../modules/ui/grid.ts";
import { MarkdownView } from "../../../modules/ui/markdown.tsx";

export function main() {
  const rows = gridRows([1, 2, 3, 4, 5], 2);
  print(rows.length);
  print(rows[2][0]);
  const document: any = MarkdownView({ source: "# café 😀\n\n[Guide](./guide.md)" });
  print(document.children[0].tag);
  print(document.children[2].children[0].props.href);
}
