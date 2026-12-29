import { programs } from "./api.ts";

// HTML element index, including legacy tags. Check the class selected by
// createElement and by cloning, and distinguish an unrelated node's prototype.
const tags: Record<string, string> = {
  Anchor: "a",
  Area: "area",
  Audio: "audio",
  BR: "br",
  Base: "base",
  Body: "body",
  Button: "button",
  Canvas: "canvas",
  DList: "dl",
  Data: "data",
  DataList: "datalist",
  Details: "details",
  Dialog: "dialog",
  Directory: "dir",
  Div: "div",
  "": "article",
  Embed: "embed",
  FieldSet: "fieldset",
  Font: "font",
  Form: "form",
  Frame: "frame",
  FrameSet: "frameset",
  HR: "hr",
  Head: "head",
  Heading: "h4",
  Html: "html",
  IFrame: "iframe",
  Image: "img",
  Input: "input",
  LI: "li",
  Label: "label",
  Legend: "legend",
  Link: "link",
  Map: "map",
  Marquee: "marquee",
  Menu: "menu",
  Meta: "meta",
  Meter: "meter",
  Mod: "ins",
  OList: "ol",
  Object: "object",
  OptGroup: "optgroup",
  Option: "option",
  Output: "output",
  Paragraph: "p",
  Param: "param",
  Picture: "picture",
  Pre: "pre",
  Progress: "progress",
  Quote: "q",
  Script: "script",
  Select: "select",
  SelectedContent: "selectedcontent",
  Slot: "slot",
  Source: "source",
  Span: "span",
  Style: "style",
  TableCaption: "caption",
  TableCell: "th",
  TableCol: "colgroup",
  Table: "table",
  TableRow: "tr",
  TableSection: "tbody",
  Template: "template",
  TextArea: "textarea",
  Time: "time",
  Title: "title",
  Track: "track",
  UList: "ul",
  Unknown: "unrecognized",
  Video: "video"
};
for (const [part, tag] of Object.entries(tags)) {
  const name = `HTML${part}Element`;
  programs.push({
    features: [`DOM interface/${name}`],
    body: `const el=document.createElement("${tag.toUpperCase()}");
  const clone=el.cloneNode(false);
  print(el.localName==="${tag}" && el.constructor.name==="${name}" &&
    clone !== el && Object.getPrototypeOf(clone)===Object.getPrototypeOf(el) &&
    Object.getPrototypeOf(document.createTextNode("x"))!==Object.getPrototypeOf(el));`,
    expected: "true"
  });
}
