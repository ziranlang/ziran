import * as upstream from "marked";
import { corpus } from "./inventory.ts";

// Every expression has a live upstream value and a source expression for each
// frontend. Values flow between operations inside the target program: no token
// tree, rendered result, or callback output comes from the Node reference.
type Expr = { value: any; ts: string; lua: string; c: string };
const expr = (value: any, ts: string, lua: string, c: string): Expr => ({
  value,
  ts,
  lua,
  c
});
const quote = (s: string) => JSON.stringify(s);
const global = (name: string) =>
  expr((upstream as any)[name], `m.${name}`, `m.${name}`, `MARKED(${name})`);

// C99 translates trigraphs even inside string literals (CommonMark 158).
const cQuote = (s: string) => quote(s).replaceAll("?", "\\?");

function literal(data: any): Expr {
  if (data && typeof data === "object" && "value" in data && "ts" in data) {
    return data;
  }
  if (Array.isArray(data)) {
    const items = data.map(literal);
    return expr(
      items.map((item) => item.value),
      `[${items.map((item) => item.ts)}]`,
      `table.array(${items.map((item) => item.lua)})`,
      items.length ? `zxv_list(${items.map((item) => item.c)})` : "zxv_array()"
    );
  }
  if (data && typeof data === "object") {
    const entries = Object.entries(data).map(([k, v]) => [k, literal(v)] as const);
    return expr(
      Object.fromEntries(entries.map(([k, v]) => [k, v.value])),
      `{${entries.map(([k, v]) => `${k}:${v.ts}`)}}`,
      `table.torecord({${entries.map(([k, v]) => `${k}=${v.lua}`)}})`,
      entries.length
        ? `zxv_record(${entries.map(([k, v]) => `${quote(k)},${v.c}`)})`
        : "zxv_object()"
    );
  }
  const text = JSON.stringify(data);
  return expr(
    data,
    text,
    data === null ? "nil" : text,
    data === null
      ? "zxv_null()"
      : typeof data === "string"
        ? `zxv_string(${cQuote(data)})`
        : typeof data === "boolean"
          ? `zxv_boolean(${data ? 1 : 0})`
          : `zxv_number(${text})`
  );
}

function get(target: Expr, key: string): Expr {
  const value = target.value[key];
  return expr(
    value,
    `(${target.ts} as any).${key}`,
    typeof target.value === "function" || Array.isArray(target.value)
      ? `m.member(${target.lua},${quote(key)})`
      : `${target.lua}.${key}`,
    `zxv_get(${target.c},zxv_string(${quote(key)}))`
  );
}

function call(fn: Expr, args: any[] = [], receiver?: Expr, construct = false): Expr {
  const inputs = args.map(literal),
    values = inputs.map((x) => x.value);
  const value = construct
    ? Reflect.construct(fn.value, values)
    : Reflect.apply(fn.value, receiver?.value, values);
  const ts = construct
    ? `new (${fn.ts} as unknown as {new(...params:any[]):any})`
    : `(${fn.ts} as any)`;
  return expr(
    value,
    `${ts}(${inputs.map((x) => x.ts)})`,
    `${fn.lua}(${inputs.map((x) => x.lua)})`,
    `zxv_call${inputs.length}(${[fn.c, ...inputs.map((x) => x.c)]})`
  );
}

const make = (name: string, ...args: any[]) =>
  call(global(name), args, undefined, true);
const method = (target: Expr, name: string, ...args: any[]) =>
  call(get(target, name), args, target);
const invoke = (name: string, ...args: any[]) => call(global(name), args);
const callback = (fn: Function, ts: string, lua: string, c: string) =>
  expr(fn, ts, lua, `zxv_bind(${c},zxv_undefined())`);
const visit = callback(
  (t: any) => t.type,
  "(t:any)=>t.type",
  "function(t) return t.type end",
  "visit"
);
const heading = callback(
  (t: any) => `[${t.text}]`,
  '(t:any)=>"["+t.text+"]"',
  'function(t) return "["..t.text.."]" end',
  "heading"
);
const preprocess = callback(
  (s: string) => "# " + s,
  '(s:string)=>"# "+s',
  'function(s) return "# "..s end',
  "preprocess"
);
const uppercase = callback(
  (t: any) => {
    if (t.type === "text") {
      t.text = t.text.toUpperCase();
    }
  },
  '(t:any)=>{if(t.type==="text"){t.text=t.text.toUpperCase();}}',
  'function(t) if t.type=="text" then t.text=string.upper(t.text) end end',
  "uppercase"
);
const bookmark = callback(
  (s: string) =>
    s.startsWith("@@") ? { type: "pin", raw: "@@", text: "here" } : undefined,
  '(s:string)=>s.startsWith("@@")?{type:"pin",raw:"@@",text:"here"}:undefined',
  'function(s) if string.sub(s,1,2)=="@@" then return table.torecord({type="pin",raw="@@",text="here"}) end end',
  "bookmark"
);
const startPin = callback(
  (s: string) => s.indexOf("@@"),
  '(s:string)=>s.indexOf("@@")',
  'function(s) local at=string.find(s,"@@",1,true) if at then return at-1 end return -1 end',
  "start_pin"
);
const customHeading = callback(
  (s: string) => (s.startsWith("! ") ? { type: "html", raw: s, text: "alert" } : false),
  '(s:string)=>s.startsWith("! ")?{type:"html",raw:s,text:"alert"}:false',
  'function(s) if string.sub(s,1,2)=="! " then return table.torecord({type="html",raw=s,text="alert"}) end return false end',
  "custom_heading"
);

export type Observation = {
  feature: string;
  name: string;
  expression: Expr;
  expected: any;
  document?: Expr;
};

export async function cases() {
  const observations: Observation[] = [];
  function observe(
    feature: string,
    expression: Expr,
    name = "behavior",
    document?: Expr
  ) {
    const value = expression.value;
    if (value === undefined) {
      throw Error(`No Marked reference value for ${feature}.${name}`);
    }
    observations.push({
      feature,
      name,
      document,
      expression,
      expected: value instanceof Promise ? value : JSON.parse(JSON.stringify(value))
    });
  }
  const doc =
    "# Example\n\nA **bold** and *italic* paragraph.\n\n> A [link](https://example.org)";
  const inline = "before ~~gone~~ `&` after";
  const table =
    "| Item | Count | Done |\n| :-- | :-: | --: |\n| a\\|b | 4 | **yes** |\n| pad |";
  const list = "3. [x] done\n4. [ ] todo\n   - nested";
  const blocks: Record<string, string> = {
    space: "\n \n",
    code: "    <code>\n    second",
    fences: '```js title="hello"\nx < y\n```',
    heading: "### Chapter 2 ###",
    hr: "- - -",
    blockquote: "> *Outer*\n>\n> > inner",
    list,
    html: "<section>\nraw\n</section>",
    def: '[ID]: /destination "title"',
    table,
    lheading: "Setext\n===",
    paragraph: "one\ntwo",
    text: "plain text"
  };
  const inlines: Record<string, string> = {
    escape: "\\*",
    tag: "<kbd>",
    link: '[label](url "title")',
    reflink: "[label][id]",
    emStrong: "**nested _em_**",
    codespan: "`` one ` two ``",
    br: "  \nnext",
    del: "~~past~~",
    autolink: "<hello@example.org>",
    url: "https://example.org/path?q=a&b=2.",
    inlineText: "plain & &#x41; *then*"
  };
  observe("defaults", global("defaults"));
  observe("getDefaults", invoke("getDefaults"));
  observe("marked", invoke("marked", doc));
  observe("parse", invoke("parse", doc));
  observe("parseInline", invoke("parseInline", inline));
  observe("lexer", invoke("lexer", doc));
  observe("parser", invoke("parser", invoke("lexer", doc)));
  observe(
    "walkTokens",
    invoke("walkTokens", invoke("lexer", list + "\n\n" + table), visit)
  );
  observe("Lexer", method(make("Lexer"), "lex", doc));
  observe("Parser", method(make("Parser"), "parse", invoke("lexer", doc)));
  observe("Marked", method(make("Marked", { breaks: true }), "parse", "one\ntwo"));
  observe(
    "Renderer",
    method(make("Renderer"), "code", { text: "a < b", lang: "ts info" })
  );
  observe("TextRenderer", method(make("TextRenderer"), "br"));
  observe("Hooks", method(make("Hooks"), "preprocess", doc));
  // As upstream does, bind the tokenizer to a lexer so all dialect rules and
  // inline queues are initialized before invoking a tokenizer method directly.
  const tokenizer = () =>
    get(make("Lexer", { gfm: true, tokenizer: make("Tokenizer") }), "tokenizer");
  observe("Tokenizer", method(tokenizer(), "heading", blocks.heading));
  for (const name of ["Renderer", "Parser", "Lexer", "Hooks", "Tokenizer"]) {
    observe(
      name + ".options",
      get(get(make(name, { breaks: true }), "options"), "breaks")
    );
  }
  observe("Marked.defaults", get(make("Marked", { gfm: false }), "defaults"));
  observe("Lexer.state", get(make("Lexer"), "state"));
  observe("Lexer.tokens", get(get(make("Lexer"), "tokens"), "links"));
  observe(
    "Lexer.tokens",
    get(method(make("Lexer"), "lex", '[Foo]: /main "Title"\n\n[foo]'), "links"),
    "definitions"
  );
  observe("Lexer.inlineQueue", get(make("Lexer"), "inlineQueue"));
  const parser = make("Parser");
  for (const key of ["renderer", "textRenderer"]) {
    const renderer = get(parser, key);
    observe(`Parser.${key}`, method(renderer, "codespan", { text: "a<b" }));
    observe(
      key === "renderer" ? "Renderer.parser" : "TextRenderer.parser",
      method(get(renderer, "parser"), "parse", invoke("lexer", "*linked*"))
    );
  }
  observe(
    "Tokenizer.lexer",
    method(get(tokenizer(), "lexer"), "inlineTokens", "**attached**")
  );
  const other = get(get(tokenizer(), "rules"), "other");
  for (const name of Object.keys(other.value)) {
    const rule = get(other, name);
    const pattern =
      typeof rule.value === "function"
        ? call(rule, [name === "listItemRegex" ? "[-+]" : 2])
        : rule;
    observe("Tokenizer.rules", get(pattern, "source"), `other.${name}`);
  }
  for (const block of [true, false]) {
    const hooks = make("Hooks");
    hooks.value.block = block;
    const configured = expr(
      hooks.value,
      `hookMode(${hooks.ts},${block})`,
      `hookMode(${hooks.lua},${block})`,
      `hook_mode(${hooks.c},zxv_boolean(${+block}))`
    );
    observe(
      "Hooks.block",
      call(method(configured, "provideLexer"), [doc]),
      block ? "block" : "inline"
    );
  }
  for (const [name, src] of Object.entries({ ...blocks, ...inlines })) {
    const extra =
      name === "reflink"
        ? [{ id: { href: "/target", title: "Title" } }]
        : ["emStrong", "del"].includes(name)
          ? [src]
          : [];
    observe("Tokenizer." + name, method(tokenizer(), name, src, ...extra));
  }
  const rendererTokens: Record<string, any> = {
    space: { raw: "\n" },
    code: { lang: "js extra", text: "a & b" },
    blockquote: { tokens: invoke("lexer", doc) },
    html: { text: "<div>hi</div>" },
    def: { tag: "id", href: "/x" },
    heading: { depth: 4, tokens: method(global("Lexer"), "lexInline", inline) },
    hr: { raw: "---" },
    list: { ordered: true, start: 3, items: [{ tokens: invoke("lexer", "item") }] },
    listitem: { tokens: invoke("lexer", "**item**") },
    checkbox: { checked: true },
    paragraph: { tokens: method(global("Lexer"), "lexInline", inline) },
    table: {
      header: [
        {
          header: true,
          align: "center",
          tokens: method(global("Lexer"), "lexInline", "Header")
        }
      ],
      rows: []
    },
    tablerow: { text: "<td>A</td>" },
    tablecell: {
      header: false,
      align: "left",
      tokens: method(global("Lexer"), "lexInline", "1")
    },
    strong: {},
    em: {},
    codespan: { text: "<code>" },
    br: { raw: "  \n" },
    del: {},
    link: { href: "https://example.org/a b", title: "T & U" },
    image: { href: "pic.png", title: "Photo" },
    text: { text: "raw > &" }
  };
  for (const [name, t] of Object.entries(rendererTokens)) {
    if (["strong", "em", "del", "link", "image"].includes(name)) {
      t.tokens = method(global("Lexer"), "lexInline", "a `&` **b**");
    }
    const renderer = get(make("Parser", { renderer: make("Renderer") }), "renderer");
    observe("Renderer." + name, method(renderer, name, t));
  }
  for (const name of Object.getOwnPropertyNames(upstream.TextRenderer.prototype)) {
    if (name === "constructor") {
      continue;
    }
    observe(
      "TextRenderer." + name,
      method(make("TextRenderer"), name, { text: "A & B", raw: "[x] " })
    );
  }
  for (const name of [
    "preprocess",
    "postprocess",
    "processAllTokens",
    "emStrongMask"
  ]) {
    observe(
      "Hooks." + name,
      method(
        make("Hooks"),
        name,
        name === "processAllTokens" ? invoke("lexer", doc) : inline
      )
    );
  }
  for (const block of [true, false]) {
    const tokens = call(method(make("Hooks"), "provideLexer", block), [doc]);
    observe("Hooks.provideLexer", tokens, block ? "block" : "inline");
    observe(
      "Hooks.provideParser",
      call(method(make("Hooks"), "provideParser", block), [tokens]),
      block ? "block" : "inline"
    );
  }
  for (const name of ["passThroughHooks", "passThroughHooksRespectAsync"]) {
    const collection = get(global("Hooks"), name);
    // size alone cannot distinguish hook sets with different members.
    for (const key of ["preprocess", "emStrongMask", "provideParser"]) {
      const has = expr(
        collection.value.has(key),
        `${collection.ts}.has(${quote(key)})`,
        `iohelper.has(${collection.lua},${quote(key)})`,
        `zxv_method1(${collection.c},"has",zxv_string(${quote(key)}))`
      );
      observe("Hooks." + name, has, key);
    }
  }
  for (const name of ["lex", "lexInline"]) {
    observe("Lexer." + name, method(global("Lexer"), name, doc), "static");
  }
  for (const name of ["lex", "inlineTokens", "blockTokens"]) {
    observe("Lexer." + name, method(make("Lexer"), name, doc));
  }
  observe(
    "Lexer.lex",
    method(make("Lexer"), "lex", "foo__bar__ пристаням__стремятся__"),
    "intraword"
  );
  const queued = method(make("Lexer"), "inline", inline, [
    { type: "text", text: "prefix", raw: "prefix" }
  ]);
  observe("Lexer.inline", queued);
  for (const name of ["parse", "parseInline"]) {
    const tokens =
      name === "parse"
        ? invoke("lexer", doc)
        : method(global("Lexer"), "lexInline", inline);
    observe("Parser." + name, method(global("Parser"), name, tokens), "static");
    observe("Parser." + name, method(make("Parser"), name, tokens), "instance");
  }
  const rules = get(global("Lexer"), "rules");
  const ruleInputs: Record<string, string> = {
    lheadingAfterDef: "Title\n===",
    newline: "\n\n",
    _backpedal: "https://example.org/item).",
    anyPunctuation: "a!",
    anyPunctuationOutsideCode: "a!",
    blockSkip: "`skip`",
    code: inlines.codespan,
    delLDelim: "~~abc",
    delRDelim: "end~~",
    emStrongLDelim: "**abc",
    emStrongRDelimAst: "end**",
    emStrongRDelimUnd: "end__",
    nolink: "[label]",
    punctuation: "!",
    text: inlines.inlineText,
    reflinkSearch: "see [a][ref]"
  };
  for (const [scope, dialects] of Object.entries(upstream.Lexer.rules)) {
    for (const [dialect, entries] of Object.entries(dialects)) {
      for (const [name, pattern] of Object.entries(entries)) {
        const rule = get(get(get(rules, scope), dialect), name);
        const id = scope + "." + dialect + "." + name;
        const input =
          (scope === "block" ? blocks[name] : inlines[name]) ?? ruleInputs[name];
        if (!input) {
          throw Error(`Missing Marked grammar case for ${id}`);
        }
        if (pattern instanceof RegExp) {
          observe("Lexer.rules", get(rule, "source"), id + ".source");
          observe("Lexer.rules", get(rule, "flags"), id + ".flags");
          // The upstream tokenizer also uses these global expressions. Start
          // each public exec with the same lastIndex on every target.
          if (pattern.global) {
            observe("Lexer.rules", method(rule, "test", ""), id + ".reset");
          }
          observe("Lexer.rules", method(rule, "exec", input), id + ".exec");
        } else {
          observe("Lexer.rules", method(rule, "exec", input), id + ".disabled");
        }
      }
    }
  }
  for (const [scope, dialect, name, src] of [
    ["block", "normal", "heading", blocks.heading],
    ["inline", "gfm", "reflinkSearch", "see [x][id]"]
  ]) {
    const rule = get(get(get(rules, scope), dialect), name);
    observe("Lexer.rules", method(rule, "exec", src), name + ".exec");
  }
  for (const level of ["inline", "block"]) {
    const pack = {
      extensions: [
        { name: "pin", level, start: startPin, tokenizer: bookmark, renderer: heading }
      ]
    };
    const input = level === "inline" ? "before @@ after `@@`" : "before\n@@\nafter";
    observe(
      "options.extensions",
      method(make("Marked", pack), "parse", input),
      level + "Start"
    );
  }
  const opts = { hooks: { preprocess }, renderer: { heading } };
  for (const [key, value] of Object.entries({
    breaks: true,
    gfm: false,
    pedantic: true,
    renderer: { heading },
    hooks: { preprocess },
    walkTokens: uppercase,
    tokenizer: { heading: customHeading },
    extensions: [
      { name: "pin", level: "inline", tokenizer: bookmark, renderer: heading }
    ]
  })) {
    const src =
      key === "pedantic"
        ? "#tight"
        : key === "tokenizer"
          ? "! alert"
          : key === "extensions"
            ? "@@ changed"
            : key === "renderer"
              ? "# Title"
              : "one\ntwo ~~old~~";
    observe("options." + key, method(make("Marked", { [key]: value }), "parse", src));
  }
  observe("options.silent", invoke("parse", 42, { silent: true }));
  for (const [prefix, target] of [
    ["Marked", make("Marked")],
    ["marked", global("marked")]
  ] as const) {
    for (const key of [
      "Lexer",
      "Tokenizer",
      "Hooks",
      "Renderer",
      "TextRenderer",
      "Parser"
    ]) {
      const factory = get(target, key);
      const obj = call(factory, [], undefined, true);
      const result =
        key === "Lexer"
          ? method(obj, "lex", inline)
          : key === "Parser"
            ? method(obj, "parse", invoke("lexer", doc))
            : key === "Hooks"
              ? method(obj, "preprocess", inline)
              : key === "Tokenizer"
                ? method(
                    get(make("Lexer", { tokenizer: obj }), "tokenizer"),
                    "escape",
                    "\\*"
                  )
                : method(obj, "codespan", { text: "a & b" });
      observe(`${prefix}.${key}`, result);
    }
    observe(prefix + ".parse", method(target, "parse", doc));
    observe(prefix + ".parseInline", method(target, "parseInline", inline));
    observe(prefix + ".lexer", method(target, "lexer", doc));
    observe(prefix + ".parser", method(target, "parser", invoke("lexer", doc)));
    observe(
      prefix + ".walkTokens",
      method(target, "walkTokens", invoke("lexer", doc), visit)
    );
    for (const key of ["options", "setOptions"]) {
      observe(
        prefix + "." + key,
        method(method(target, key, { breaks: true }), "parse", "a\nb")
      );
    }
    observe(prefix + ".use", method(method(target, "use", opts), "parse", "hook"));
  }
  observe("marked.getDefaults", method(global("marked"), "getDefaults"));
  observe("marked.defaults", get(get(global("marked"), "defaults"), "breaks"));
  observe(
    "options",
    method(invoke("options", invoke("getDefaults")), "parse", "text\nline")
  );
  observe(
    "setOptions",
    method(invoke("setOptions", { breaks: true }), "parse", "text\nline")
  );
  observe("use", method(invoke("use", { renderer: { heading } }), "parse", "# title"));
  const reset = invoke("setOptions", invoke("getDefaults"));
  observe("setOptions", method(reset, "parse", "# reset"), "reset");
  for (const [name, src] of Object.entries({
    ...blocks,
    table,
    list,
    reference: '[one][id] ![**alt**][id]\n\n[ID]: <a b> "Title"',
    nested: "- Top\n  - Child\n  - Second\n- End",
    loose: "- [ ] a\n\n- b\n",
    unicode: "## Café 世界\r\n\r\n[🚀](https://example.org/日本)",
    raw: "<pre>1 < 2</pre>\nnext",
    entities: "&#65; &#x1F600; &amp; \" < > '",
    breaks: "one  \ntwo\\\nthree",
    empty: "",
    unclosed: "~~~txt\nunclosed",
    html: "<div>\nraw &\n</div>\n\nnext"
  })) {
    observe("parse", invoke("parse", src), name);
    observe("lexer", invoke("lexer", src), name);
  }
  for (const [name, src] of Object.entries({
    ...inlines,
    nested: "***both*** and **outer *inner* text**",
    email: "Contact a@b.example or www.example.org.",
    image: '![**bold** and `a & b`](photo.png "Image")',
    escaped: "\\* no \\* and foo_bar_baz",
    links: "[a [nested] label](https://example.org/a_(b))",
    raw: "<code>& < 3</code> &",
    invalid: "[*foo]( and `open"
  })) {
    observe("parseInline", invoke("parseInline", src), name);
    observe("Lexer.lexInline", method(global("Lexer"), "lexInline", src), name);
  }
  for (const { example, markdown } of JSON.parse(corpus.toString())) {
    const source = expr(markdown, "source", "source", "source");
    for (const op of ["parse", "lexer"]) {
      observe(op, invoke(op, source), `commonmark-${example}`, literal(markdown));
    }
  }
  observe("options.async", invoke("parse", doc, { async: true }));
  for (const item of observations) {
    item.expected = await item.expected;
  }
  return observations;
}
