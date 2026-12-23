/* tests/ui/inline_blocks.py moves the mouse and presses the button. */
import { signal } from "ziran";
const open = signal(false);
export default () => (
  <window title="Inline blocks" width={300} height={200}>
    <style>{`.h { height: 60px; background: #eee } .h div { background: #fc8 } .h:hover div { display: inline } a { color: blue }`}</style>
    <div className="h">
      Text <div>part</div> end
    </div>
    <button
      onClick={() => {
        open.value = !open.value;
      }}
    >
      Open
    </button>
    <div>
      Before <a href="#">link {open.value ? <div>Block in the link</div> : null}</a>{" "}
      after
    </div>
  </window>
);
