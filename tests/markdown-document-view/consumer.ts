import { print } from "ziran";
import { MarkdownView, MarkdownDocumentView } from "../../modules/ui/markdown";
import { parseDocument } from "../../modules/text/markdown_format";
import { parseFragment } from "../../modules/text/html_format";
import { readme } from "./fixture";
import mark from "./images/mark.png";

export interface Node {
  tag: string;
  props: Record<string, any>;
  children: unknown[];
}

function check(ok: boolean, message: string) {
  if (!ok) {
    throw "Markdown document regression: " + message;
  }
}

function collect(value: unknown, result: Node[]) {
  if (Array.isArray(value)) {
    for (let i = 0; i < value.length; i++) {
      collect(value[i], result);
    }
  } else if (value !== null && typeof value === "object") {
    const node = value as Node;
    if (typeof node.tag === "string") {
      result.push(node);
    }
    collect(node.children, result);
  }
}

export function nodes(value: unknown): Node[] {
  const result: Node[] = [];
  collect(value, result);
  return result;
}

export function text(value: unknown): string {
  if (typeof value === "string" || typeof value === "number") {
    return String(value);
  }
  if (Array.isArray(value)) {
    let result = "";
    for (let i = 0; i < value.length; i++) {
      result += text(value[i]);
    }
    return result;
  }
  return value !== null && typeof value === "object"
    ? text((value as Node).children)
    : "";
}

function tags(value: unknown, tag: string): Node[] {
  const found: Node[] = [],
    all = nodes(value);
  for (let i = 0; i < all.length; i++) {
    if (all[i].tag === tag) {
      found.push(all[i]);
    }
  }
  return found;
}

function destination(
  value: unknown,
  tag: string,
  property: string,
  href: string
): Node | undefined {
  const all = tags(value, tag);
  for (let i = 0; i < all.length; i++) {
    if (all[i].props[property] === href) {
      return all[i];
    }
  }
  return undefined;
}

function semantics(view: unknown) {
  check(text(tags(view, "h1")).includes("README document regression"), "heading");
  check(text(tags(view, "h2")).includes("Installation"), "subheading");
  check(
    text(tags(view, "strong")).includes("strong") &&
      text(tags(view, "em")).includes("emphasized"),
    "inline emphasis"
  );
  check(
    text(tags(view, "s")).includes("removed") ||
      text(tags(view, "del")).includes("removed"),
    "GFM strike"
  );
  check(
    text(view).includes("Entities: & © 🌱. Escaped: *literal*."),
    "entities and escapes"
  );
  const ordered = tags(view, "ol");
  check(
    ordered.length === 1 && Number(ordered[0].props.start) === 3,
    "ordered list start"
  );
  check(
    tags(ordered[0], "ul").length === 2 && text(ordered[0]).includes("Deep child"),
    "nested lists remain inside ordered item"
  );
  const tasks = tags(view, "input");
  check(
    tasks.length === 2 &&
      tasks[0].props.type === "checkbox" &&
      tasks[0].props.checked === true &&
      tasks[1].props.checked !== true &&
      tasks[0].props.disabled === true &&
      tasks[1].props.disabled === true,
    "GFM task states"
  );
  check(
    text(tags(view, "blockquote")).includes("Quoted guidance") &&
      tags(tags(view, "blockquote"), "ul").length === 1,
    "blockquote structure"
  );
  check(
    tags(view, "table").length === 1 &&
      tags(view, "th").length === 2 &&
      tags(view, "td").length === 4,
    "GFM table cells"
  );
  check(
    text(tags(view, "pre")).includes("const literal = '<node>&amp;';"),
    "fenced code remains literal"
  );
  check(text(tags(view, "code")).includes("inline()"), "inline code");
  const guide = destination(
    view,
    "a",
    "href",
    "https://ziran-lang.org/docs?mode=read&lang=en"
  );
  check(
    guide !== undefined && guide.props.title === "SDK guide" && text(guide) === "Guide",
    "reference destination/title"
  );
  check(
    destination(view, "a", "href", "./docs/start.md#install") !== undefined &&
      destination(view, "a", "href", "#installation") !== undefined,
    "relative and fragment destinations retained"
  );
  const image = destination(view, "img", "src", "./images/mark.svg");
  check(
    image !== undefined &&
      image.props.alt === "Project mark" &&
      image.props.title === "Project image",
    "image metadata retained"
  );
  check(
    tags(view, "details").length === 1 &&
      text(tags(view, "summary")) === "Raw HTML summary" &&
      text(view).includes("Raw HTML content ©."),
    "raw HTML semantic content"
  );
  check(tags(view, "script").length === 0, "scripts not rendered or executed");
  const anchors = tags(view, "a");
  let inactive = 0;
  for (let i = 0; i < anchors.length; i++) {
    if (text(anchors[i]).startsWith("Inactive ")) {
      inactive++;
      check(
        anchors[i].props.href === undefined && anchors[i].props.onClick === undefined,
        "script destinations remain inert"
      );
    }
  }
  check(inactive === 4, "unsafe link labels retained");
  const all = nodes(view);
  for (let i = 0; i < all.length; i++) {
    check(
      all[i].props.onerror === undefined && all[i].props.onError === undefined,
      "raw event attributes removed"
    );
  }
  check(
    tags(view, "hr").length === 1 && text(view).includes("Final paragraph."),
    "document end retained"
  );
}

export function verify() {
  const nul = parseFragment(
    '<p title="A\u0000B">before\u0000after &#0; &#x1F331; &#128;</p><p>tail</p>'
  );
  check(
    nul.children.length === 2 && nul.children[0].attributes!.title === "A�B",
    "embedded NUL attribute replacement and input length"
  );
  check(
    nul.children[0].children![0].text === "beforeafter � 🌱 €" &&
      nul.children[1].children![0].text === "tail",
    "body NUL ignored and numeric references decoded"
  );
  const document = parseDocument(readme, { gfm: true });
  const rawScript = MarkdownView({
    source: "<script>globalThis.__markdownScriptRan = true;</script>\n\nRetained text.",
    options: { tagfilter: false }
  });
  check(
    tags(rawScript, "script").length === 0 &&
      !text(rawScript).includes("globalThis.__markdownScriptRan") &&
      text(rawScript).includes("Retained text."),
    "raw script nodes discarded when tagfilter is disabled"
  );
  const before = JSON.stringify(document);
  const view = MarkdownView({
    source: readme,
    id: "readme",
    className: "consumer-readme"
  });
  const parsed = MarkdownDocumentView({ document, id: "parsed-readme" });
  semantics(view);
  semantics(parsed);
  check(JSON.stringify(document) === before, "document input is immutable");
  check(
    (view as unknown as Node).props.id === "readme" &&
      String((view as unknown as Node).props.className).includes("consumer-readme"),
    "common props retained"
  );
  let opened = "";
  const resolved = MarkdownView({
    source: readme,
    resolveUrl: (href, kind) =>
      href.startsWith("./")
        ? "https://ziran-lang.org/repository/" + href.slice(2)
        : href,
    onLink: (href) => {
      opened = href;
    }
  });
  const link = destination(
    resolved,
    "a",
    "href",
    "https://ziran-lang.org/repository/docs/start.md#install"
  );
  check(
    link !== undefined && typeof link.props.onClick === "function",
    "relative link resolver and interaction"
  );
  link!.props.onClick();
  check(
    opened === "https://ziran-lang.org/repository/docs/start.md#install",
    "link callback destination"
  );
  check(
    destination(
      resolved,
      "img",
      "src",
      "https://ziran-lang.org/repository/images/mark.svg"
    ) !== undefined,
    "relative image resolver"
  );
  const pendingSource =
    "Before pending image.\n\n![Pending mark](./images/mark.png)\n\nAfter pending image.";
  for (let i = 0; i < 2; i++) {
    let loaded = false;
    const options = {
      source: pendingSource,
      resolveImage: () => (loaded ? mark : i === 0 ? undefined : null)
    };
    const pending = MarkdownView(options);
    check(
      tags(pending, "img").length === 0,
      "pending image has no invalid host source"
    );
    check(
      text(pending).includes("Before pending image.") &&
        text(pending).includes("After pending image."),
      "pending image retains surrounding content"
    );
    loaded = true;
    const ready = tags(MarkdownView(options), "img");
    check(
      ready.length === 1 && ready[0].props.src === mark,
      "cached document resolves newly ready actual image"
    );
  }
  let imageCalls = 0;
  let secondOpened = "";
  const repeated = MarkdownView({
    source: readme,
    resolveUrl: (href) =>
      href.startsWith("./") ? "https://ziran-lang.org/second/" + href.slice(2) : href,
    resolveImage: () => {
      imageCalls++;
      return mark;
    },
    onLink: (href) => {
      secondOpened = href;
    }
  });
  check(imageCalls === 2, "repeated source applies fresh image resolver");
  const secondLink = destination(
    repeated,
    "a",
    "href",
    "https://ziran-lang.org/second/docs/start.md#install"
  );
  check(secondLink !== undefined, "repeated source applies fresh URL resolver");
  secondLink!.props.onClick();
  check(
    secondOpened === "https://ziran-lang.org/second/docs/start.md#install" &&
      opened === "https://ziran-lang.org/repository/docs/start.md#install",
    "repeated source applies fresh link callback"
  );
  const redirected = MarkdownView({
    source: "[Link](https://ziran-lang.org/)",
    resolveUrl: () => "javascript:alert(1)",
    onLink: () => {
      opened = "unsafe";
    }
  });
  const redirectedLink = tags(redirected, "a")[0];
  check(
    redirectedLink.props.href === undefined &&
      redirectedLink.props.onClick === undefined &&
      text(redirectedLink) === "Link",
    "resolver cannot enable script scheme"
  );
  const tableSource = "| a | b |\n| --- | --- |\n| c | d |";
  check(
    tags(MarkdownView({ source: tableSource }), "table").length === 1,
    "changed source parsed"
  );
  const plain = MarkdownView({
    source: tableSource,
    options: { gfm: false }
  });
  check(tags(plain, "table").length === 0, "source options respected");
  check(
    tags(MarkdownView({ source: "one\ntwo", options: { breaks: false } }), "br")
      .length === 0,
    "soft line break option"
  );
  check(
    tags(MarkdownView({ source: "one\ntwo", options: { breaks: true } }), "br")
      .length === 1,
    "repeated source uses changed break option"
  );
  print("PASS Markdown document view README semantics");
  return view;
}
