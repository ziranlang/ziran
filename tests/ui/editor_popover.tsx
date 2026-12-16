import { signal } from "ziran";

const value = signal("");
const open = signal(false);

function Editor() {
  return (
    <main>
      <textarea
        id="editor"
        value={value.value}
        onInput={(text) => {
          value.value = text;
          open.value = true;
        }}
        style="width:300px;height:200px;background:#232323;color:#ffffff"
      />
      <div
        id="notice"
        popover="manual"
        popoverPlacement="top-start"
        popoverOpen={open.value}
        popoverX={64}
        popoverY={72}
        onDismiss={() => {
          open.value = false;
        }}
        style="width:164px;height:52px;background:#25d790"
      >
        <button
          onClick={() => {
            open.value = false;
          }}
        >
          Dismiss
        </button>
      </div>
    </main>
  );
}

export default (
  <window title="Editor popover regression" w={360} h={260}>
    <Editor />
  </window>
);
