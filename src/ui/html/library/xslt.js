// XSLTProcessor. The engine transforms texts with the system's libxslt: see dom_transform.h.
const XSL = "http://www.w3.org/1999/XSL/Transform";
const XHTML = "http://www.w3.org/1999/xhtml";

function needNode(value, method, position = 1) {
  if (!(value instanceof Node)) {
    throw new TypeError(
      `Failed to execute '${method}' on 'XSLTProcessor': parameter ${position} is not of type 'Node'.`
    );
  }
}

function needArguments(method, given, wanted) {
  if (given < wanted) {
    throw new TypeError(
      `Failed to execute '${method}' on 'XSLTProcessor': ${wanted} argument${
        wanted > 1 ? "s" : ""
      } required, but only ${given} present.`
    );
  }
}

/** The name of a parameter as libxslt takes it. */
const named = (space, name) => (space ? `{${space}}${name}` : `${name}`);

/** What the style sheet makes of SOURCE: a text, and whether it is xml, html or text. */
function transform(processor, source) {
  const { sheet, values } = own(processor, "transformer");
  if (!sheet) {
    return null;
  }
  const text = host(
    "transform",
    sheet.text,
    new XMLSerializer().serializeToString(source),
    [...values].flat().map(String)
  );
  if (text === null) {
    return null;
  }
  const html = /^\s*(<!DOCTYPE[^>]*>\s*)?<html[\s>]/i.test(text);
  const method = sheet.method ?? (html ? "html" : "xml");
  // libxml2 ends a document with a new line.
  return { text: method === "text" ? text : text.replace(/\n$/, ""), method };
}

class XSLTProcessor {
  constructor() {
    states.set(this, { kind: "transformer", sheet: null, values: new Map() });
  }
  importStylesheet(style) {
    const state = own(this, "transformer");
    needArguments("importStylesheet", arguments.length, 1);
    needNode(style, "importStylesheet");
    // The result comes back as UTF-8, whatever a file of it would be.
    const copy = style.cloneNode(true);
    let method;
    for (const output of (copy.documentElement ?? copy).getElementsByTagNameNS(
      XSL,
      "output"
    )) {
      output.removeAttribute("encoding");
      method = output.getAttribute("method") ?? method;
    }
    state.sheet = { text: new XMLSerializer().serializeToString(copy), method };
  }
  transformToDocument(source) {
    own(this, "transformer");
    needArguments("transformToDocument", arguments.length, 1);
    needNode(source, "transformToDocument");
    const made = transform(this, source);
    if (!made) {
      return null;
    }
    const parser = new DOMParser();
    if (made.method !== "text") {
      const type = made.method === "html" ? "text/html" : "application/xml";
      return parser.parseFromString(made.text, type);
    }
    const page = parser.parseFromString(
      `<html xmlns="${XHTML}">\n<head><title></title></head>\n<body>\n<pre></pre>\n</body>\n</html>`,
      "application/xhtml+xml"
    );
    page.querySelector("pre").textContent = made.text;
    return page;
  }
  transformToFragment(source, output) {
    own(this, "transformer");
    needArguments("transformToFragment", arguments.length, 2);
    needNode(source, "transformToFragment");
    if (!(output instanceof Document)) {
      throw new TypeError(
        "Failed to execute 'transformToFragment' on 'XSLTProcessor': parameter 2 is not of type 'Document'."
      );
    }
    const made = transform(this, source);
    if (!made) {
      return null;
    }
    const fragment = output.createDocumentFragment();
    if (made.method === "text") {
      fragment.append(made.text);
    } else if (made.method === "html") {
      const body = output.createElement("body");
      body.innerHTML = made.text;
      fragment.append(...body.childNodes);
    } else {
      const page = new DOMParser().parseFromString(
        `<x>${made.text.replace(/^<\?xml[^>]*\?>\s*/, "").replace(/^<!DOCTYPE[^>]*>\s*/, "")}</x>`,
        "application/xml"
      );
      fragment.append(...page.documentElement.childNodes);
    }
    return fragment;
  }
  setParameter(space, name, value) {
    const { values } = own(this, "transformer");
    needArguments("setParameter", arguments.length, 3);
    values.set(named(space, name), String(value));
  }
  getParameter(space, name) {
    const { values } = own(this, "transformer");
    needArguments("getParameter", arguments.length, 2);
    return values.get(named(space, name)) ?? null;
  }
  removeParameter(space, name) {
    const { values } = own(this, "transformer");
    needArguments("removeParameter", arguments.length, 2);
    values.delete(named(space, name));
  }
  clearParameters() {
    own(this, "transformer").values.clear();
  }
  reset() {
    const state = own(this, "transformer");
    state.sheet = null;
    state.values.clear();
  }
}

return web({
  XSLTProcessor
});
