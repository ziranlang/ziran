import type { MarkupCase } from "./markup.ts";

function template(
  id: string,
  input: string,
  expected: string,
  context = "div",
  document = false
): MarkupCase {
  return {
    id,
    input,
    expected,
    context,
    document,
    feature:
      context === "template"
        ? "sections/parsing.html#parsing-html-fragments"
        : "sections/parsing.html#parsing-main-intemplate"
  };
}

export const templates: MarkupCase[] = [
  template(
    "template-form-block-end",
    "<template><form><div></form>x",
    "<template><form><div></div></form>x</template>"
  ),
  template(
    "template-form-implied-paragraph-end",
    "<template><form><p></form>x",
    "<template><form><p></p></form>x</template>"
  ),
  template(
    "template-form-inline-end",
    "<template><form><span></form>x",
    "<template><form><span></span></form>x</template>"
  ),
  template(
    "template-form-formatting-end",
    "<template><form><b></form>x",
    "<template><form><b></b></form><b>x</b></template>"
  ),
  template(
    "template-form-nested",
    "<template><form><form>x</form>y</form>z",
    "<template><form><form>x</form>y</form>z</template>"
  ),
  template(
    "template-form-scope-barrier",
    "<template><form><object></form>x",
    "<template><form><object>x</object></form></template>"
  ),
  template(
    "template-form-paragraph-inline-end",
    "<template><form><p><span></form>x",
    "<template><form><p><span></span></p></form>x</template>"
  ),
  template(
    "template-form-repeated-end",
    "<template><form><div></form>x</div>y</form>z",
    "<template><form><div></div></form>xyz</template>"
  ),
  template(
    "template-basic",
    "<template><p>A</template>B",
    "<template><p>A</p></template>B"
  ),
  template(
    "template-text",
    "<template>A&amp;B<!--C--></template>D",
    "<template>A&amp;B<!--C--></template>D"
  ),
  template(
    "template-nested",
    "<template>A<template>B</template>C</template>D",
    "<template>A<template>B</template>C</template>D"
  ),
  template(
    "template-head",
    "<template><title>T</title><style>x>y</style><p>A</template>B",
    "<template><title>T</title><style>x>y</style><p>A</p></template>B"
  ),
  template(
    "template-script",
    "<template><script>1<2</script><p>A</template>B",
    "<template><script>1<2</script><p>A</p></template>B"
  ),
  template(
    "template-formatting",
    "<b>0<template><i>1</template>2</b>3",
    "<b>0<template><i>1</i></template>2</b>3"
  ),
  template(
    "template-adoption",
    "<template><b>A<p>B</b>C</template>D",
    "<template><b>A</b><p><b>B</b>C</p></template>D"
  ),
  template("template-eof", "<template><p>A", "<template><p>A</p></template>"),
  template(
    "template-nested-eof",
    "<template>A<template>B",
    "<template>A<template>B</template></template>"
  ),
  template(
    "template-html-body",
    "<template><html x=y><body x=y>A</body>B</html>C</template>D",
    "<template>ABC</template>D"
  ),
  template(
    "template-ignore-early-end",
    "<template></div></p><tr><td>A</template>B",
    "<template><tr><td>A</td></tr></template>B"
  ),
  template(
    "template-table",
    "<template><table><tr><td>A</table>B</template>C",
    "<template><table><tbody><tr><td>A</td></tr></tbody></table>B</template>C"
  ),
  template(
    "template-row",
    "<template><tr><td>A<td>B</tr></template>C",
    "<template><tr><td>A</td><td>B</td></tr></template>C"
  ),
  template(
    "template-cell",
    "<template><td>A<th>B</template>C",
    "<template><td>A</td><th>B</th></template>C"
  ),
  template(
    "template-section",
    "<template><tbody><tr><td>A</tbody></template>B",
    "<template><tbody><tr><td>A</td></tr></tbody></template>B"
  ),
  template(
    "template-columns",
    "<template><col><col>x<p>y</template>Z",
    "<template><col><col></template>Z"
  ),
  template(
    "template-column-group",
    "<template><colgroup><col></colgroup></template>Z",
    "<template><colgroup><col></colgroup></template>Z"
  ),
  template(
    "template-caption",
    "<template><caption><b>A</caption><tr><td>B</template>C",
    "<template><caption><b>A</b></caption><tbody><tr><td>B</td></tr></tbody></template>C"
  ),
  template(
    "template-table-marker",
    "<b>0<template><tr><td><i>A</template>1<p>2",
    "<b>0<template><tr><td><i>A</i></td></tr></template>1<p>2</p></b>"
  ),
  template(
    "template-inside-table",
    "<table><template><tr><td>A</template><tr><td>B</table>C",
    "<table><template><tr><td>A</td></tr></template><tbody><tr><td>B</td></tr></tbody></table>C"
  ),
  template(
    "template-inside-row",
    "<table><tr><template><td>A</template><td>B</table>C",
    "<table><tbody><tr><template><td>A</td></template><td>B</td></tr></tbody></table>C"
  ),
  template(
    "template-inside-cell",
    "<table><tr><td>A<template><td>B</template>C</table>D",
    "<table><tbody><tr><td>A<template><td>B</td></template>C</td></tr></tbody></table>D"
  ),
  template(
    "template-nested-table-mode",
    "<template><tr><td>A<template><tr><td>B</template>C</template>D",
    "<template><tr><td>A<template><tr><td>B</td></tr></template>C</td></tr></template>D"
  ),
  template(
    "template-form",
    "<form id=a><template><form id=b><input></form><input></template><input></form>",
    '<form id="a"><template><form id="b"><input></form><input></template><input></form>'
  ),
  template(
    "template-form-end",
    "<form id=a><template></form><input></template><input></form>",
    '<form id="a"><template><input></template><input></form>'
  ),
  template(
    "template-extra-close",
    "A</template>B<template>C</template></template>D",
    "AB<template>C</template>D"
  ),
  template(
    "template-context-row",
    "<tr><td>A<td>B",
    "<tr><td>A</td><td>B</td></tr>",
    "template"
  ),
  template("template-context-cell", "<td>A<th>B", "<td>A</td><th>B</th>", "template"),
  template(
    "template-context-ignore-end",
    "</template><tr><td>A",
    "<tr><td>A</td></tr>",
    "template"
  ),
  template(
    "template-context-nested",
    "A<template><tr><td>B</template>C",
    "A<template><tr><td>B</td></tr></template>C",
    "template"
  ),
  template(
    "template-context-form",
    "<form><input></form><input>",
    "<form><input></form><input>",
    "template"
  ),
  template(
    "template-document-head",
    "<!doctype html><template><p>A</template><p>B",
    "<!DOCTYPE html><html><head><template><p>A</p></template></head><body><p>B</p></body></html>",
    "html",
    true
  ),
  template(
    "template-document-body",
    "<!doctype html><p>A<template><p>B</template>C",
    "<!DOCTYPE html><html><head></head><body><p>A<template><p>B</p></template>C</p></body></html>",
    "html",
    true
  ),
  template(
    "template-document-eof",
    "<!doctype html><template><p>A",
    "<!DOCTYPE html><html><head><template><p>A</p></template></head><body></body></html>",
    "html",
    true
  ),
  template(
    "template-document-after-head",
    "<!doctype html><head></head><template><p>A</template><p>B",
    "<!DOCTYPE html><html><head><template><p>A</p></template></head><body><p>B</p></body></html>",
    "html",
    true
  )
];
