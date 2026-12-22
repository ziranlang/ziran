import { signal } from "ziran";
import { RichEditor, richEditorState } from "ziran/ui/rich-editor";

const text = signal("First line and more words\nSome **bold** tail words");
const state = richEditorState();
const plain = signal("");

export default (
  <window title="Editor keys" w={420} h={600}>
    <main style="display:flex;flex-direction:column;height:100%">
      <p id="echo" style="height:80px;margin:0;overflow:hidden">
        {text.value}
      </p>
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
      />
      <input
        id="plain"
        value={plain.value}
        onInput={(next: string) => {
          plain.value = next;
        }}
      />
    </main>
  </window>
);
