// Each fixture exercises the named grammar in the production cascade. Union
// grammar coverage records the tested alternative, not every possible value.
type Case = readonly [
  string,
  string,
  string,
  Record<string, unknown>,
  ("inline" | "sheet" | "middle" | "backdrop")?
];
const value = (type: string, text: string, expected: Record<string, unknown>): Case => [
  "grammar-" + type.replace(/[^a-z0-9-]/gi, "-"),
  "types/" + type,
  text,
  expected
];
const selector = (
  type: string,
  text: string,
  mode: "sheet" | "middle" | "backdrop" = "sheet"
): Case => [
  "grammar-" + type,
  "types/" + type,
  text + "{width:37px}",
  { width: 37 },
  mode
];

export const cases: Case[] = [
  value("alpha-value for <color>", "background-color:rgb(10 20 30 / 1)", {
    bg: 0x0a141e
  }),
  value("color-base", "color:rebeccapurple", { color: 0x663399 }),
  value("legacy-rgb-syntax", "color:rgb(10, 20, 30)", { color: 0x0a141e }),
  value("legacy-rgba-syntax", "color:rgba(10, 20, 30, 1)", { color: 0x0a141e }),
  value("modern-rgb-syntax", "color:rgb(10 20 30)", { color: 0x0a141e }),
  value("modern-rgba-syntax", "color:rgba(10 20 30 / 100%)", { color: 0x0a141e }),
  value("legacy-hsl-syntax", "color:hsl(120, 100%, 50%)", { color: 0x00ff00 }),
  value("legacy-hsla-syntax", "color:hsla(120, 100%, 50%, 1)", { color: 0x00ff00 }),
  value("modern-hsla-syntax", "color:hsla(120 100% 50% / 1)", { color: 0x00ff00 }),
  value("hue", "color:hsl(.5turn 100% 50%)", { color: 0x00ffff }),
  value("border-style", "border:2px solid #123456", {
    border: 2,
    border_color: 0x123456
  }),
  value("line-style", "border:3px solid #123456", { border: 3 }),
  value("outline-line-style", "outline:3px solid #123456", { outline: 3 }),
  value("border-width", "border-width:3px", { border: 3 }),
  value("line-width", "outline:3px solid #123456", { outline: 3 }),
  value("margin-width", "margin:3px 5px", { margin: [3, 5, 3, 5] }),
  value("padding-width", "padding:3px 5px", { padding: [3, 5, 3, 5] }),
  value("box-size", "width:37px", { width: 37, width_mode: 1 }),
  value("self-position", "align-self:center", { align_self: 1 }),
  value("content-position", "justify-content:center", { justify: 1 }),
  value("content-distribution", "justify-content:space-evenly", { justify: 5 }),
  value("display-inside", "display:flex", { display: 2 }),
  value("display-outside", "display:block", { display: 1 }),
  value("display-box", "display:none", { display: 3 }),
  value("font-weight-absolute", "font-weight:700", { weight: 70 }),
  value("shadow", "box-shadow:1px 2px 3px 4px #123456", {
    shadows: 1,
    shadow_color: 0xff123456
  }),
  value("spread-shadow", "box-shadow:1px 2px 3px 4px #123456", {
    shadows: 1,
    shadow_color: 0xff123456
  }),
  value("declaration", "width:37px", { width: 37 }),
  value("declaration-list", "width:37px;height:23px", { width: 37, height: 23 }),
  value("declaration-value", "--size:calc(30px + 7px);width:var(--size)", {
    width: 37
  }),
  value("dashed-ident", "--custom-size:37px;width:var(--custom-size)", { width: 37 }),
  selector("type-selector", "div"),
  selector("simple-selector", ".card"),
  selector("subclass-selector", ".card"),
  selector("compound-selector", "div.card.selected#target"),
  selector("compound-selector-list", ".missing, div.card.selected"),
  selector("complex-selector", "main.container > div.card"),
  selector("complex-real-selector", "main.container > div.card"),
  selector("complex-real-selector-list", "main > .missing, main > div.card"),
  selector("complex-selector-list", "main > .missing, main > div.card"),
  selector("complex-selector-unit", "div.card"),
  selector("combinator", "main > .card"),
  selector("selector-list", ".missing, .container > .card"),
  selector("pseudo-class-selector", ".card:nth-child(2n + 2)", "middle"),
  selector("pseudo-element-selector", "dialog::backdrop", "backdrop"),
  selector("pseudo-compound-selector", "dialog::backdrop", "backdrop"),
  selector("attr-name", "[id]"),
  selector("attr-matcher", "[id^=tar]"),
  selector("attr-modifier", '[class~="CARD" i]'),
  selector("a-n-plus-b", ".card:nth-child(2n + 2)", "middle")
];
