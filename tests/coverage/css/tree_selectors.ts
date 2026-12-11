type Case = readonly [string, string, string, Record<string, unknown>, string];
export const styleCases: Case[] = [];

function match(
  id: string,
  selector: string,
  yes: boolean,
  mode = "tree",
  feature?: string
) {
  styleCases.push([
    "tree-" + id,
    feature ?? "selectors/" + selector,
    `#target{width:3px}${selector}{width:37px}`,
    { width: yes ? 37 : 3 },
    mode
  ]);
}

match(
  "nth-last-child",
  "#target:nth-last-child(3)",
  true,
  "tree",
  "selectors/:nth-last-child()"
);
match(
  "nth-last-child-negative",
  "#target:nth-last-child(-n+2)",
  false,
  "tree",
  "selectors/:nth-last-child()"
);
match(
  "first-of-type",
  "#target:first-of-type",
  true,
  "tree-first",
  "selectors/:first-of-type"
);
match(
  "first-of-type-negative",
  "#target:first-of-type",
  false,
  "tree",
  "selectors/:first-of-type"
);
match(
  "last-of-type",
  "#target:last-of-type",
  true,
  "tree-last",
  "selectors/:last-of-type"
);
match(
  "last-of-type-negative",
  "#target:last-of-type",
  false,
  "tree",
  "selectors/:last-of-type"
);
match(
  "only-of-type",
  "#target:only-of-type",
  true,
  "tree-single-type",
  "selectors/:only-of-type"
);
match(
  "only-of-type-negative",
  "#target:only-of-type",
  false,
  "tree",
  "selectors/:only-of-type"
);
match(
  "nth-of-type",
  "#target:nth-of-type(even)",
  true,
  "tree",
  "selectors/:nth-of-type()"
);
match(
  "nth-of-type-negative",
  "#target:nth-of-type(odd)",
  false,
  "tree",
  "selectors/:nth-of-type()"
);
match(
  "nth-last-of-type",
  "#target:nth-last-of-type(2n)",
  true,
  "tree",
  "selectors/:nth-last-of-type()"
);
match(
  "nth-last-of-type-negative",
  "#target:nth-last-of-type(3)",
  false,
  "tree",
  "selectors/:nth-last-of-type()"
);
match("adjacent", ".second+#target", true, "tree", "selectors/+");
match("adjacent-negative", ".first+#target", false, "tree", "selectors/+");
match("sibling", ".first~#target", true, "tree", "selectors/~");
match("sibling-negative", ".missing~#target", false, "tree", "selectors/~");
match("sibling-cache", ".first~#target", false, "tree-cache", "selectors/~");
match(
  "type-cache",
  "#target:last-of-type",
  true,
  "tree-type-cache",
  "selectors/:last-of-type"
);
match("language", "#target:lang(de)", true, "tree", "selectors/:lang()");
match("language-list", '#target:lang(en,"de-DE")', true, "tree", "selectors/:lang()");
match(
  "language-extended",
  '#target:lang("de-*-DE")',
  true,
  "tree",
  "selectors/:lang()"
);
match("language-case", "#target:lang(DE-latn-de)", true, "tree", "selectors/:lang()");
match("language-negative", "#target:lang(fr)", false, "tree", "selectors/:lang()");
match("direction", "#target:dir(rtl)", true, "tree", "selectors/:dir()");
match("direction-negative", "#target:dir(ltr)", false, "tree", "selectors/:dir()");
match("enabled", "#target:enabled", true, "enabled", "selectors/:enabled");
match("checked", "#target:checked", true, "checked", "selectors/:checked");
match(
  "indeterminate",
  "#target:indeterminate",
  true,
  "indeterminate",
  "selectors/:indeterminate"
);
match("root", "#target:root", true, "root", "selectors/:root");
match("root-negative", "#target:root", false, "tree", "selectors/:root");
for (const [index, expression] of [
  "2",
  "2n",
  "-n + 3",
  "n- 1",
  "+2n - 2",
  "EVEN"
].entries()) {
  match(
    "nth-valid-" + index,
    `#target:nth-of-type(${expression})`,
    true,
    "tree",
    "selectors/:nth-of-type()"
  );
}
for (const [index, expression] of [
  "odd trailing",
  "evenly",
  "+ 2n",
  "2 n",
  "n 1",
  "n+-1",
  "n+",
  "2147483648n",
  "1.5n",
  "n of .card"
].entries()) {
  match(
    "nth-invalid-" + index,
    `#target:nth-of-type(${expression})`,
    false,
    "tree",
    "selectors/:nth-of-type()"
  );
}
for (const [id, selector, supported] of [
  ["nth", ":nth-last-child(2n+1)", true],
  ["nth-invalid", ":nth-child(odd garbage)", false],
  ["type", ":only-of-type", true],
  ["sibling", "main>.first + span~div", true],
  ["repeated", ".first+~div", false],
  ["trailing", ".first +", false],
  ["leading", "+ .first", false],
  ["lang", ':lang("de-*-DE",en)', true],
  ["lang-invalid", ":lang(en,)", false],
  ["lang-empty", ":lang()", false],
  ["dir", ":dir(rtl)", true],
  ["dir-invalid", ":dir(auto)", false],
  ["plain-arguments", ":only-child(2)", false],
  ["nth-no-arguments", ":nth-child", false]
] as const) {
  styleCases.push([
    "tree-supports-" + id,
    "atrules/@supports",
    `#target{width:3px}@supports selector(${selector}){#target{width:37px}}`,
    { width: supported ? 37 : 3 },
    "sheet"
  ]);
}
styleCases.push([
  "tree-is-specificity",
  "selectors/:is()",
  ":is(#missing,.card){width:37px}.card.selected{width:3px}",
  { width: 37 },
  "tree"
]);
styleCases.push([
  "tree-nested-specificity",
  "selectors/:not()",
  ":not(:is(#missing,.absent)){width:37px}.card.selected{width:3px}",
  { width: 37 },
  "tree"
]);

match("state-cache", ".first:hover~#target", true, "tree-state-cache", "selectors/~");
match(
  "ancestor-is-cache",
  ":is(.container:hover>#target)",
  true,
  "tree-ancestor-cache",
  "selectors/:is()"
);
match(
  "ancestor-not-cache",
  "#target:not(.container:hover>#target)",
  false,
  "tree-ancestor-cache",
  "selectors/:not()"
);
match(
  "quoted-parenthesis",
  '#target:not([data-label=")"]):nth-of-type(2)',
  true,
  "tree",
  "selectors/:not()"
);
match(
  "forgiving-list",
  "#target:is(:unknown-state,.card)",
  true,
  "tree",
  "types/forgiving-selector-list"
);
match("simple-list", ".missing,#target", true, "tree", "types/simple-selector-list");

styleCases.push([
  "tree-forgiving-specificity",
  "types/forgiving-selector-list",
  ":is(#missing:future-state,.card){width:37px}.card.selected{width:3px}",
  { width: 3 },
  "tree"
]);
match(
  "invalid-not-arm",
  "#target:is(:not(:future-state),.missing)",
  false,
  "tree",
  "types/forgiving-selector-list"
);

match(
  "nested-forgiving",
  "#target:is(:is(:future-state,.card))",
  true,
  "tree",
  "types/forgiving-selector-list"
);
match(
  "empty-forgiving-negation",
  "#target:not(:is(:future-state))",
  true,
  "tree",
  "types/forgiving-selector-list"
);
