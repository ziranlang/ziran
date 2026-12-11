type Token = {
  kind: string;
  text?: string;
  number?: number | null;
  integer?: boolean;
  hash_id?: boolean;
  truncated?: boolean;
};
type Case = { id: string; feature: string; text: string; expected: Token[] };
const token = (id: string, feature: string, text: string, expected: Token[]): Case => ({
  id: "syntax-" + id,
  feature: "types/" + feature,
  text,
  expected: [...expected, { kind: "eof" }]
});

export const cases: Case[] = [
  token("ident", "ident-token", "--café", [{ kind: "ident", text: "--café" }]),
  token("escaped-ident", "ident-token", "w\\69 dth", [
    { kind: "ident", text: "width" }
  ]),
  token("escaped-non-bmp", "ident-token", "\\1f331 leaf", [
    { kind: "ident", text: "🌱leaf" }
  ]),
  token("replacement-escape", "ident-token", "\\0 x\\d800 y\\110000", [
    { kind: "ident", text: "�x�y�" }
  ]),
  token("escaped-newline-invalid", "delim-token", "\\\nx", [
    { kind: "delim", text: "\\" },
    { kind: "whitespace" },
    { kind: "ident", text: "x" }
  ]),
  token("function", "function-token", "c\\61lc(1)", [
    { kind: "function", text: "calc" },
    { kind: "number", number: 1 },
    { kind: ")" }
  ]),
  token("at", "at-keyword-token", "@m\\65 dia", [
    { kind: "at-keyword", text: "media" }
  ]),
  token("hash", "hash-token", "#target", [
    { kind: "hash", text: "target", hash_id: true }
  ]),
  token("hash-unrestricted", "hash-token", "#123", [
    { kind: "hash", text: "123", hash_id: false }
  ]),
  token("string", "string-token", '"hello\\a world"', [
    { kind: "string", text: "hello\nworld" }
  ]),
  token("string-continuation", "string-token", '"hello\\\r\nworld"', [
    { kind: "string", text: "helloworld" }
  ]),
  token("string-eof", "string-token", '"hello', [{ kind: "string", text: "hello" }]),
  token("bad-string", "bad-string-token", '"hello\nworld', [
    { kind: "bad-string", text: "hello" },
    { kind: "whitespace" },
    { kind: "ident", text: "world" }
  ]),
  token("url", "url-token", "url( icon\\20 leaf.svg )", [
    { kind: "url", text: "icon leaf.svg" }
  ]),
  token("url-quoted", "function-token", 'url("icon.svg")', [
    { kind: "function", text: "url" },
    { kind: "string", text: "icon.svg" },
    { kind: ")" }
  ]),
  token("bad-url", "bad-url-token", "url(icon leaf.svg)", [{ kind: "bad-url" }]),
  token("bad-url-recovery", "bad-url-token", 'url(a"b) width', [
    { kind: "bad-url" },
    { kind: "whitespace" },
    { kind: "ident", text: "width" }
  ]),
  token("delim", "delim-token", "+", [{ kind: "delim", text: "+" }]),
  token("number", "number-token", "-.25e+2", [
    { kind: "number", number: -25, integer: false }
  ]),
  token("integer", "number-token", "+25", [
    { kind: "number", number: 25, integer: true }
  ]),
  token("number-decimal-boundary", "number-token", "1.e2", [
    { kind: "number", number: 1, integer: true },
    { kind: "delim", text: "." },
    { kind: "ident", text: "e2" }
  ]),
  token("number-exponent-boundary", "dimension-token", "1e+", [
    { kind: "dimension", number: 1, text: "e" },
    { kind: "delim", text: "+" }
  ]),
  token("hex-is-dimension", "dimension-token", "0x10", [
    { kind: "dimension", number: 0, text: "x10" }
  ]),
  token("number-overflow", "number-token", "1e999", [{ kind: "number", number: null }]),
  token("percentage", "percentage-token", "25%", [{ kind: "percentage", number: 25 }]),
  token("dimension", "dimension-token", "2p\\78", [
    { kind: "dimension", number: 2, text: "px" }
  ]),
  token("whitespace", "whitespace-token", " \r\n\t\f", [{ kind: "whitespace" }]),
  token("comment-between-tokens", "ident-token", "a/**/b", [
    { kind: "ident", text: "a" },
    { kind: "ident", text: "b" }
  ]),
  token("unclosed-comment", "eof-token", "/* unfinished", []),
  token("cdo", "CDO-token", "<!--", [{ kind: "CDO" }]),
  token("cdc", "CDC-token", "-->", [{ kind: "CDC" }]),
  ...[":", ";", ",", "(", ")", "[", "]", "{", "}"].map((c) =>
    token(
      "punctuation-" + c.charCodeAt(0),
      ({ ":": "colon", ";": "semicolon", ",": "comma" } as Record<string, string>)[c]
        ? ({ ":": "colon", ";": "semicolon", ",": "comma" } as Record<string, string>)[
            c
          ] + "-token"
        : c + "-token",
      c,
      [{ kind: c }]
    )
  ),
  token("eof", "eof-token", "", []),
  token("long-token", "ident-token", "x".repeat(600), [
    { kind: "ident", truncated: true }
  ])
];

export const styleCases = [
  ["escaped-property-width", "properties/width", "w\\69 dth:37px", { width: 37 }],
  [
    "escaped-property-function",
    "functions/calc()",
    "w\\69 dth:c\\61lc(30px + 7p\\78)",
    { width: 37 }
  ],
  [
    "escaped-custom-property",
    "functions/var()",
    "--\\77 idth:37px;width:var(--width)",
    { width: 37 }
  ],
  [
    "reject-invalid-property-ident",
    "properties/width",
    "width:37px;2width:50px",
    { width: 37 }
  ]
] as const;
