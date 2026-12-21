// Exercise the same TSX-to-C generator used by both live galleries.
import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { join } from "node:path";
import test from "node:test";

const source = `
export function Labels() {
  const [count, setCount] = useState(3);
  const [name, setName] = useState("Tea");
  const [item, setItem] = useState({ price: 4 });
  return <main>
    <span>{count + " items"}</span>
    <span>{"Using " + name}</span>
    <span>{\`\${name}: \${count + 1} at \${item.price}%\`}</span>
    <span>{"Total " + count + count}</span>
    <span>{count + 1 + " more"}</span>
  </main>;
}
export default <window title="Labels"><Labels /></window>;`;

test("gallery C joins format numeric and dynamic values after arithmetic", () => {
  const generated = JSON.parse(
    execFileSync(process.execPath, [join(import.meta.dirname, "gallery-examples.js")], {
      input: JSON.stringify({ library: "mui", sources: { Labels: source } }),
      encoding: "utf8"
    })
  ).Labels;
  for (const call of [
    'zx_join(zx_text(count), " items")',
    'zx_join("Using ", name)',
    'zx_join(name, ": ", zx_text((count + 1)), " at ", zx_text(zx_get(item, "price")), "%")',
    'zx_join("Total ", zx_text(count), zx_text(count))',
    'zx_join(zx_text((count + 1)), " more")'
  ]) {
    assert.ok(generated.c.includes(call), call);
  }
  assert.doesNotMatch(generated.js + generated.lua, /zx_(?:join|text)\(/);
});
