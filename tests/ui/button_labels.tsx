import { bounds, print, signal } from "ziran";
import "ziran/mui/foundation.css";
import "ziran/mui/controls.css";
import "ziran/mui/platform.css";
import { createTheme } from "ziran/mui/theme";

/* The left half changes its labels with CSS, the right half has them written that way. */
const names = [
  "material",
  "upper",
  "sharp",
  "lower",
  "words",
  "parent",
  "narrow",
  "loose",
  "desktop",
  "link",
  "theme"
];
const plain = createTheme({ typography: { button: { textTransform: "none" } } })!;
const wanted = signal("save board");
const written = signal("SAVE BOARD");
const frames = signal(0);

function frame(): boolean {
  frames.value++;
  if (frames.value === 3) {
    wanted.value = "keep board";
    written.value = "KEEP BOARD";
  }
  if (frames.value === 10) {
    for (const half of ["styled", "written"]) {
      for (const name of names) {
        const box = bounds(`${half}-${name}`)!;
        print(
          `sample ${half}-${name}=${box.x % 240},${box.y},${box.width},${box.height}`
        );
      }
    }
    print("ready");
  }
  return frames.value < 12;
}

const half =
  "display:flex;flex-direction:column;align-items:flex-start;gap:4px;width:240px";

export default () => (
  <window title="Button labels" w={480} h={540}>
    <div onFrame={frame} className="mui" style="display:flex">
      <div style={half}>
        <button id="styled-material" className="mui-outlined">
          Show {() => wanted.value}
        </button>
        <button id="styled-upper" style="text-transform:uppercase">
          {() => wanted.value}
        </button>
        <button id="styled-sharp" style="text-transform:uppercase;letter-spacing:2px">
          Straße über
        </button>
        <button id="styled-lower" style="text-transform:lowercase">
          Save BOARD
        </button>
        <button id="styled-words" style="text-transform:capitalize">
          save this board
        </button>
        <div style="text-transform:uppercase">
          <button id="styled-parent" style="text-transform:inherit">
            from its parent
          </button>
        </div>
        <button id="styled-narrow" style="text-transform:uppercase;width:90px">
          several long words here
        </button>
        <button id="styled-loose">{"two   words\n and more "}</button>
        <div style={plain.style}>
          <button id="styled-theme" className="mui-outlined">
            Close board
          </button>
        </div>
        <div className="mui-platform-gtk">
          <button id="styled-desktop" className="mui-outlined" style="appearance:none">
            Open board
          </button>
          <div id="styled-link">
            <a href="#board" className="mui-outlined">
              Read more
            </a>
          </div>
        </div>
      </div>
      <div style={half}>
        <button id="written-material" className="mui-outlined">
          SHOW {() => written.value}
        </button>
        <button id="written-upper">{() => written.value}</button>
        <button id="written-sharp" style="letter-spacing:2px">
          STRASSE ÜBER
        </button>
        <button id="written-lower">save board</button>
        <button id="written-words">Save This Board</button>
        <div>
          <button id="written-parent">FROM ITS PARENT</button>
        </div>
        <button id="written-narrow" style="width:90px">
          SEVERAL LONG WORDS HERE
        </button>
        <button id="written-loose">two words and more</button>
        <div>
          <button
            id="written-theme"
            className="mui-outlined"
            style="text-transform:none"
          >
            Close board
          </button>
        </div>
        <div className="mui-platform-gtk">
          <button
            id="written-desktop"
            className="mui-outlined"
            style="appearance:none;text-transform:none"
          >
            Open board
          </button>
          <div id="written-link">
            <a href="#board" className="mui-outlined" style="text-transform:none">
              Read more
            </a>
          </div>
        </div>
      </div>
    </div>
  </window>
);
