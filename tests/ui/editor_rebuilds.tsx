import { signal } from "ziran";
import { RichEditor, richEditorState } from "ziran/ui/rich-editor";

const text = signal("First line\nSecond line");
const covered = signal(false);
const state = richEditorState();

function Page() {
  return (
    <main style="display:flex;flex-direction:column;height:100%">
      <button
        id="cover"
        onClick={() => {
          covered.value = !covered.value;
        }}
      >
        Cover
      </button>
      {covered.value ? (
        <p id="covering">Covered</p>
      ) : (
        <div>
          <RichEditor
            id="page"
            state={() => state}
            value={() => text.value}
            onInput={(next: string) => {
              text.value = next;
            }}
            label="Page"
            toolbar={false}
            deferNativeLayout={true}
            fill={true}
          />
        </div>
      )}
    </main>
  );
}

export default (
  <window title="Editor rebuilds" w={420} h={600}>
    <Page />
  </window>
);
