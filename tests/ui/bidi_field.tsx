/* The fields of bidi_field.py: a line of tests/ui/bidi_carets.txt in each. */
import { signal } from "ziran";

const cases: [string, string][] = [
  ["ltr", "ab אבג cd"],
  ["rtl", "אב abc גד"],
  ["ltr", "ab אב 12 גד!"],
  ["rtl", "אב 12 cd!"],
  ["rtl", "abc"],
  ["auto", "אב cd"],
  ["auto", "cd אב"]
];
const values = cases.map(([_, text]) => signal(text));
const look =
  "display:block;box-sizing:border-box;width:480px;height:40px;margin:0;padding:0;border:0;" +
  "border-radius:0;background:#fff;color:#f00;font:20px 'Liberation Mono';outline:none";

export default (
  <window title="Bidi field" w={480} h={280}>
    <main style="background:#fff">
      {cases.map(([dir], index) => (
        <input
          id={`field-${index}`}
          dir={dir}
          style={look}
          value={values[index].value}
          onInput={(next: string) => {
            values[index].value = next;
          }}
        />
      ))}
    </main>
  </window>
);
