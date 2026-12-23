// What the selectors of querySelectorAll, matches and closest find in a page, and which
// rules of its style sheets count.
import { print } from "ziran";

const PAGE =
  "<main id=top lang=de><p class='a b' title='x y'>1<i>2</i></p><p>3</p><p class='c md:flex'></p><p class=empty><!--c--></p>" +
  "<ul><li>1</li><li class=k>2</li><li>3</li><li class=k>4</li><li>5</li></ul>" +
  "<form id=f><fieldset disabled><legend><input id=l></legend><input id=i1 name=n1></fieldset><input id=i2 type=CHECKBOX checked><input id=i3 required>" +
  "<input id=i4 type=number min=1 max=3 value=5><input id=i5 placeholder=p><textarea id=t readonly>x</textarea>" +
  "<select id=s><option value=1>a<option selected>b</select><button id=b1>ok</button><button type=button id=b2>no</button></form>" +
  "<a href='/x'>l</a><a>n</a><div dir=rtl><span id=:r1:>s</span></div><details open><summary>q</summary></details>" +
  "<svg><linearGradient id=g></linearGradient></svg><x-y></x-y><b data-n='a-b'>z</b></main>";

const STYLE =
  "<style>main p { color: rgb(1, 2, 3) } p.a { color: rgb(4, 5, 6) } #t > p + p { color: rgb(7, 8, 9) } p:is(#q, i) , .b { color: rgb(9, 9, 9) } :where(#t) i { color: rgb(1, 1, 1) } i { color: rgb(2, 2, 2) } li:nth-child(2) { display: none } p::before { content: 'x'; color: rgb(3, 3, 3) } .a::before { color: rgb(5, 5, 5) } p:nope, b { color: rgb(8, 8, 8) } b { color: rgb(6, 6, 6) }</style>";
const STYLED =
  "<main id=t><p class=a>1</p><p class='a b'>2<i>3</i></p></main><p class=b>4<b>5</b></p><ul><li>1</li><li>2</li></ul>";

const SELECTORS = [
  "main p, main p.a",
  "main>p",
  "p + p",
  "p ~ p",
  "p.a.b",
  "P.a",
  "p:not(.a, .c)",
  "p:is(.a, .c) i",
  "p:where(.a)",
  ":is()",
  ":is(p, ::before)",
  "[title]",
  "[title~=y]",
  "[title='X y']",
  "[title='X y' i]",
  "[type=checkbox]",
  "[data-n|=a]",
  "[title^='x ']",
  "[title$=y]",
  "[title*=' ']",
  "[title*='']",
  "[class]",
  "li:nth-child(odd)",
  "li:nth-child(2n of .k)",
  "li:nth-last-child(-n+2)",
  "li:nth-of-type(3)",
  "li:first-child",
  "li:last-child",
  "p:only-child",
  "i:only-child",
  "p:first-of-type",
  "summary:only-of-type",
  "p:empty",
  ":root",
  ":root > body main",
  "main:lang(de)",
  "i:lang(DE)",
  "i:lang(en)",
  "span:dir(rtl)",
  "p:dir(ltr)",
  "main:has(> p > i)",
  "p:has(+ ul)",
  "li:has(~ .k)",
  "p:has(i, b)",
  "input:disabled",
  "input:enabled",
  "input:checked",
  "option:checked",
  ":required",
  "input:optional",
  "input:invalid",
  "input:valid",
  ":out-of-range",
  ":in-range",
  ":placeholder-shown",
  "textarea:read-only",
  "input:read-write",
  "button:default",
  "a:link",
  "a:any-link",
  "details:open",
  "x-y:defined",
  "p:defined",
  "p:hover",
  "p::before",
  "p:before",
  "linearGradient",
  "lineargradient",
  "#\\:r1\\:",
  ".md\\:flex",
  "#\\67",
  "*|p.a",
  "|p.a",
  "main /* c */ > ul",
  " ul ",
  "ul\n li",
  "p>i+b",
  "",
  "p,",
  ",p",
  "p > ",
  "> p",
  "p >> i",
  "p..a",
  "#1",
  "p:nope",
  "p::nope",
  "[a=]",
  "[a",
  "p:not()",
  "p:nth-child(x)",
  "p:nth-child()",
  "a|b",
  "p || i",
  "p{}",
  "p:has(:has(i))",
  "!"
];

function name(node: any): string {
  return node.id
    ? "#" + node.id
    : node.localName + (node.className ? "." + node.className.length : "");
}

function answer(text: () => any): string {
  try {
    return String(text());
  } catch (error: any) {
    return error.name + ": " + error.message;
  }
}

export function main() {
  const page: any = document;
  page.body.innerHTML = PAGE;
  for (const text of SELECTORS) {
    print(
      JSON.stringify(text) +
        " " +
        answer(() => Array.from(page.querySelectorAll(text)).map(name).join(" "))
    );
  }
  const top = page.getElementById("top");
  const item = page.querySelector("li.k");
  print(
    answer(() => [
      name(item.closest("ul, main")),
      name(item.closest("main > *")),
      item.closest("p"),
      item.matches("ul > .k"),
      item.matches("p")
    ])
  );
  print(
    answer(() => [
      top.querySelectorAll(":scope > p").length,
      top.querySelectorAll("body p").length,
      page.querySelectorAll(":scope > body").length
    ])
  );
  const parts = page.createDocumentFragment();
  parts.append(page.createElement("p"), page.createElement("b"));
  print(
    answer(() => [
      parts.querySelectorAll(":scope > p").length,
      parts.querySelector("p + b").localName,
      parts.querySelectorAll(":root").length
    ])
  );
  print(answer(() => item.matches("li:")));
  print(answer(() => item.closest("..")));
  print(answer(() => parts.querySelector("[")));
  page.head.innerHTML = STYLE;
  page.body.innerHTML = STYLED;
  for (const node of page.querySelectorAll("p, i, b, li")) {
    const style = getComputedStyle(node);
    print(
      [
        node.localName,
        style.color,
        style.display,
        getComputedStyle(node, "::before").color
      ].join(" ")
    );
  }
}
