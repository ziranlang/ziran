import { print, signal } from "ziran";
import type { Resource } from "ziran";
import { MarkdownView } from "../../modules/ui/markdown";
import mark from "../markdown-document-view/images/mark.png";
import "./view.css";

// Reuse the identical source/cache entry through every transition.
const source =
  "BEFORE pending images\n\n![First pending](first.png)\n\nBETWEEN pending images\n\n![Second pending](second.png)\n\nAFTER pending images";
const first = signal(false);
const second = signal(false);

function resolveImage(src: string): Resource | null | undefined {
  if (src === "first.png") {
    return first.value ? mark : undefined;
  }
  if (src === "second.png") {
    return second.value ? mark : null;
  }
  print("ERROR unexpected destination " + src);
  return undefined;
}

export default (
  <window title="Markdown pending image regression" w={640} h={600} bg="#111111">
    <main>
      <div className="controls">
        <button
          id="first"
          onClick={() => {
            first.value = true;
            print("READY first");
          }}
        >
          Resolve undefined
        </button>
        <button
          id="second"
          onClick={() => {
            second.value = true;
            print("READY second");
          }}
        >
          Resolve null
        </button>
        <button
          id="reset"
          onClick={() => {
            first.value = false;
            second.value = false;
            print("RESET pending");
          }}
        >
          Reset
        </button>
      </div>
      {MarkdownView({ id: "readme", source, resolveImage })}
    </main>
  </window>
);
