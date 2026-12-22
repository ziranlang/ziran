// A page and its controls without colors of their own. text_color.py builds it once for
// each value of `page` and looks at the colors in the window.
import { bounds, print, signal } from "ziran";
import { readSystemTheme } from "ziran/theme/system";

const page: string = "plain";
// Loading the desktop's theme must not change the colors of the page.
if (readSystemTheme().state !== "ready") {
  throw new Error("no system theme");
}
const styles: Record<string, string> = {
  dark: "color-scheme: dark;",
  both: "color-scheme: light dark;",
  own: "color: #ffffff;"
};
const backgrounds: Record<string, string> = {
  light: "#eef2f7",
  native: "#eef2f7",
  own: "#101418"
};
const names = ["text", "button", "input", "filled", "select"];
const frames = signal(0);
const box = "width: 200px; height: 36px; margin: 4px;";
const control = `${box} appearance: ${page === "native" ? "auto" : "none"};`;

export default (
  <window title="Text color" w={300} h={260} bg={backgrounds[page]}>
    <div
      style={styles[page] ?? ""}
      onFrame={() => {
        frames.value++;
        if (frames.value === 3) {
          const boxes = names.map((name) => {
            const place = bounds(name)!;
            return `${name}=${[place.x, place.y, place.width, place.height].join(",")}`;
          });
          print(`view=300x260 ${boxes.join(" ")}`);
        }
        return frames.value < 5;
      }}
    >
      <style>{page === "sheet" ? ":root { color-scheme: dark; }" : ""}</style>
      <p id="text" style={box}>
        MMMM text
      </p>
      <div>
        <button id="button" style={control}>
          MMMM
        </button>
      </div>
      <div>
        <input id="input" value="MMMM" style={control} />
      </div>
      <div>
        <input id="filled" value="MMMM" style={`${control} background: #ffffff;`} />
      </div>
      <div>
        <select id="select" value="a" style={control}>
          <option value="a">MMMM</option>
        </select>
      </div>
    </div>
  </window>
);
