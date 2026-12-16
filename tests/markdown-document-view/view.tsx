import { verify } from "./consumer";
import { readme } from "./fixture";
import { MarkdownView } from "../../modules/ui/markdown";
import mark from "./images/mark.png";

verify();
const view = MarkdownView({ source: readme, id: "readme", resolveImage: () => mark });
export default (
  <window title="Markdown document regression" w={940} h={760}>
    <main id="fixture">{view}</main>
  </window>
);
