import { focus, signal } from "ziran";

const draft = signal("");
const observed = signal("");
const events = signal("");
const saved = signal("");
const password = signal("");

function Editor() {
  return (
    <main>
      <textarea
        id="draft"
        value={draft.value}
        onInput={(text) => {
          draft.value = text;
          return { nativeTextOnly: true };
        }}
        onBlur={() => {
          saved.value = draft.value;
        }}
      />
      <input
        id="observed"
        value={observed.value}
        onInput={(text) => {
          events.value += "i";
          if (text === "focus") {
            focus("draft", 3);
            return { nativeTextOnly: true };
          }
          if (text !== "reject") {
            observed.value = text === "rewrite" ? "OK" : text;
          }
        }}
        onSelectionChange={(event) => {
          events.value += "s" + event.anchor + "," + event.caret;
        }}
        onBlur={() => {
          events.value += "b";
        }}
      />
      <input
        id="password"
        type="password"
        value={password.value}
        onInput={(text) => {
          password.value = text;
        }}
      />
      <p id="events">{events.value}</p>
      <p id="saved">{saved.value}</p>
      <textarea id="tall" style="height:1200px" value="Long entry" />
      <textarea id="disabled" disabled value="Disabled" />
    </main>
  );
}

export default (
  <window title="Native editor selection" w={360} h={360}>
    <Editor />
  </window>
);
