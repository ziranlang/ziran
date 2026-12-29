import { verify } from "./api.ts";

// Chromium currently exposes the insertion and streaming methods with its
// experimental web platform features enabled. Compare final DOM and identity.
for (const root of ["Element", "ShadowRoot", "NonDocumentTypeChildNode"]) {
  const sibling = root === "NonDocumentTypeChildNode";
  const setup = `const host=document.createElement('div');const root=${root === "ShadowRoot" ? "host.attachShadow({mode:'open'})" : "host"};root.innerHTML='<i>A</i>B<u>C</u>';const original=root.firstChild;const anchor=original.nextSibling;`;
  for (const op of sibling
    ? ["before", "after", "replaceWith"]
    : ["append", "prepend", "set"]) {
    for (const stream of [false, true]) {
      if (op === "set" && !stream) {
        continue;
      }
      for (const unsafe of [false, true]) {
        const method =
          (stream
            ? "stream" + (op === "set" ? "" : op[0].toUpperCase() + op.slice(1))
            : op) +
          "HTML" +
          (unsafe ? "Unsafe" : "");
        const newNode = unsafe ? '<b onclick="x">D&amp;E</b>' : "<b>D&amp;E</b>";
        const [a, b, c] = ["<i>A</i>", "B", "<u>C</u>"];
        const expected: { [name: string]: string } = {
          append: a + b + c + newNode,
          prepend: newNode + a + b + c,
          set: newNode,
          before: a + newNode + b + c,
          after: a + b + newNode + c,
          replaceWith: a + newNode + c
        };
        const check = `print(root.innerHTML===${JSON.stringify(expected[op])} && ${op === "set" ? "original.parentNode===null" : "original.parentNode===root"} && ${op === "replaceWith" || op === "set" ? "anchor.parentNode===null" : "anchor.parentNode===root"});`;
        const target = sibling ? "anchor" : "root";
        const call = stream
          ? `const writer=${target}.${method}().getWriter();writer.write('<b onclick="x">D&am');writer.write('p;E</b>');writer.close().then(()=>{${check}});`
          : `${target}.${method}('<b onclick="x">D&amp;E</b>');${check}`;
        verify([`${root}.${method}(${stream ? "" : "html, "}options)`], setup + call);
      }
    }
  }
}
