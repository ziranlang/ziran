import { createRoot, useState } from "../../modules/react";
import { createDocument } from "../../modules/text/marked";

const sample = "# Field notes\n\n**Route** · ~~North~~ South";
const button =
  "background:#e0ece6;color:#18533f;border:0;border-radius:7px;padding:10px 14px;font:600 14px system-ui";
const label = "display:block;font:600 14px system-ui;margin:14px 0 6px";

function Editor() {
  const [source, write] = useState<string>(sample);
  const [inline, setInline] = useState(false);
  const [gfm, setGfm] = useState(true);
  const [document] = useState(createDocument);
  const html = inline
    ? document.parseInline(source, { gfm })
    : document.parse(source, { gfm });
  return (
    <section style="padding:16px;margin:auto;max-width:720px;background:#fff;color:#183a32;font:16px system-ui">
      <div style="display:flex;flex-wrap:wrap;gap:8px">
        <button id="marked-mode" style={button} onClick={() => setInline(!inline)}>
          {inline ? "Inline" : "Block"}
        </button>
        <button id="marked-gfm" style={button} onClick={() => setGfm(!gfm)}>
          {gfm ? "GFM on" : "GFM off"}
        </button>
        <button
          id="marked-reset"
          style={button}
          onClick={() => {
            write(sample);
            setInline(false);
            setGfm(true);
          }}
        >
          Reset
        </button>
      </div>
      <label htmlFor="marked-source" style={label}>
        Markdown
      </label>
      <textarea
        id="marked-source"
        style="box-sizing:border-box;width:100%;height:108px;resize:vertical;border:1px solid #9eb6aa;border-radius:8px;padding:12px;color:#183a32;background:#f8fbfa;font:15px/1.5 monospace"
        value={source}
        onInput={(value: string) => write(value)}
      />
      <div style={label}>HTML</div>
      <pre
        id="marked-output"
        style="margin:0;min-height:70px;white-space:pre-wrap;overflow-wrap:anywhere;background:#12372e;color:#caf2db;padding:12px;border-radius:8px;font:14px/1.5 monospace"
      >
        {html}
      </pre>
    </section>
  );
}

const render = createRoot(Editor);
export default (
  <window title="Marked" w={600} h={420}>
    {render()}
  </window>
);
