// Emit copyable entry files from the small set of constructs in the galleries.
// This is a documentation generator. Fail on new syntax so examples cannot drift
// silently from the live TSX. All entries call the same installed modules.
import ts from "typescript";
import * as prettier from "prettier";
import { readFileSync } from "node:fs";

const q = JSON.stringify;
const luaKeywords = new Set(
  "and break do else elseif end false for function if in local nil not or repeat return then true until while".split(
    " "
  )
);
const K = ts.SyntaxKind;
const indent = (text) => text.replace(/^./gm, (s) => "  " + s);
const join = (values) => values.join(", ");
const cli = JSON.parse(readFileSync(0, "utf8"));

function example(source, library, lang, css) {
  const file = ts.createSourceFile(
    "example.tsx",
    source,
    ts.ScriptTarget.Latest,
    true,
    ts.ScriptKind.TSX
  );
  const view = file.statements.find(ts.isFunctionDeclaration);
  const cui = library === "cui";
  const c = lang === "c";
  const globals = [],
    init = [],
    functions = [],
    body = [];
  const setters = new Map(),
    types = new Map(),
    callbacks = new Set();
  // Remember which expressions produce ordinary C scalars. ZX calls can
  // consume those directly. Only convert when storing into a Value.
  const numbers = new Set();
  const predicates = new Map();
  function number(code) {
    if (c) {
      numbers.add(code);
    }
    return code;
  }
  function boolean(condition) {
    if (!c) {
      return String(condition);
    }
    const code = `zx_bool(${condition})`;
    predicates.set(code, condition);
    return code;
  }
  const literal = q;
  const scalar = (s) => numbers.has(s) || (c && types.get(s) === "number");
  const value = (s) =>
    c && (scalar(s) || s.startsWith('"') || callbacks.has(s)) ? `zx(${s})` : s;
  const numeric = (s) => (c && !scalar(s) ? number(`zx_number(${s})`) : s);
  const assign = (name, s) => `${name} = ${scalar(name) ? numeric(s) : value(s)}`;
  const none = c ? "zx_undefined()" : "nil";
  function truth(s) {
    if (c) {
      return predicates.get(s) ?? (scalar(s) ? s : `zx_truth(${s})`);
    }
    if (types.get(s) === "string") {
      return `(${s} ~= "")`;
    }
    if (types.get(s) === "number") {
      return `(${s} ~= 0)`;
    }
    return s;
  }
  const text = (s) => `tostring(${s})`;
  const concat = (a, b) => `${a} .. ${b}`;
  const line = (s) => s + (c ? ";" : "");
  const unsupported = (n) => {
    throw Error(
      `${view.name.text}: unsupported ${K[n.kind]} ${n.getText(file).slice(0, 120)}`
    );
  };
  function table(fields) {
    if (!fields.length) {
      return "{}";
    }
    const content = join(fields);
    return content.length > 58 || content.includes("\n")
      ? `{\n${indent(fields.join(",\n"))}\n}`
      : `{ ${content} }`;
  }
  function record(entries) {
    if (c) {
      return entries.length
        ? `zx_props(${join(entries.flatMap(([k, v]) => [q(k), v]))})`
        : "zx_object()";
    }
    return `table.torecord ${table(entries.map(([k, v]) => `${/^[A-Za-z_]\w*$/.test(k) && !luaKeywords.has(k) ? k : `[${q(k)}]`} = ${v}`))}`;
  }
  function list(values) {
    if (c) {
      return values.length ? `zx_list(${join(values)})` : "zx_array()";
    }
    const content = join(values);
    return content.length > 58 || content.includes("\n")
      ? `table.array(\n${indent(values.join(",\n"))}\n)`
      : `table.array(${content})`;
  }
  function method(n) {
    const receiver = expr(n.expression.expression),
      name = n.expression.name.text;
    if (name === "map" && n.expression.expression.expression.name.text === "slice") {
      // The paginated table shows two rows on each page.
      const slice = n.expression.expression;
      const row = n.arguments[0];
      if (
        slice.arguments[0].getText(file) !== "page * 2" ||
        slice.arguments[1].getText(file) !== "page * 2 + 2" ||
        row.parameters[0].name.text !== "size"
      ) {
        unsupported(n);
      }
      const index = numeric("page") + " * 2";
      functions.push(
        c
          ? `static Value render_row(Value size) { return ${expr(row.body)}; }`
          : `local function render_row(size)\n  return ${indent(expr(row.body)).trimStart()}\nend`
      );
      return list(
        [0, 1].map(
          (i) =>
            `render_row(${c ? `zx_get(sizes, ${index} + ${i})` : `sizes[${index} + ${i + 1}]`})`
        )
      );
    }
    if (name === "slice" && receiver === "sizes") {
      return receiver;
    }
    const args = n.arguments.map((a) => expr(a));
    if (name === "round") {
      return c
        ? number(`floor(${numeric(args[0])} + 0.5)`)
        : `math.floor(${args[0]} + 0.5)`;
    }
    if (name === "push") {
      return c
        ? `zx_method(${receiver}, "push", ${args[0]})`
        : `table.insert(${receiver}, ${args[0]})`;
    }
    if (name === "slice" && n.arguments[0].getText(file) === "-23") {
      return c
        ? `zx_method(${receiver}, "slice", -23)`
        : `{unpack(${receiver}, math.max(1, #${receiver} - 22))}`;
    }
    if (name === "split" && n.arguments[0].text === "\n") {
      return c
        ? `zx_method(${receiver}, "split", "\\n")`
        : `${receiver}:gsub("[^\\n]", "")`;
    }
    unsupported(n);
  }
  function handler(n, prefix) {
    const params = n.parameters?.map((p) => p.name.text) ?? [];
    let name = prefix;
    for (let i = 2; callbacks.has(name); i++) {
      name = prefix + i;
    }
    callbacks.add(name);
    const lines = [];
    if (ts.isBlock(n.body)) {
      lines.push(...n.body.statements.map(stmt));
    } else if (
      ts.isCallExpression(n.body) &&
      setters.has(n.body.expression.getText(file))
    ) {
      lines.push(line(expr(n.body)));
    } else {
      lines.push(line("return " + expr(n.body)));
    }
    if (!c && ts.isArrowFunction(n)) {
      return `function(${join(params)})\n${indent(lines.join("\n"))}\nend`;
    }
    if (c) {
      const result = lines.at(-1)?.startsWith("return ") ? "Value" : "void";
      const parameters = join(params.map((p) => `Value ${p}`)) || "void";
      functions.push(
        `static ${result} ${name}(${parameters}) {\n${lines.join("\n")}\n}`
      );
    } else {
      functions.push(
        `local function ${name}(${join(params)})\n${indent(lines.join("\n"))}\nend`
      );
    }
    return name;
  }
  function host(tag, props, children) {
    if (cui && !c) {
      return record([
        ["tag", literal(tag)],
        ["props", props],
        ["children", children]
      ]);
    }
    return c
      ? `html(${q(tag)}, ${props}, ${children})`
      : `react.createElement(${q(tag)}, ${props}, ${children})`;
  }
  function windowRoot(child) {
    let root = file.statements.find(ts.isExportAssignment).expression;
    if (ts.isParenthesizedExpression(root)) {
      root = root.expression;
    }
    if (root.openingElement.tagName.text !== "window") {
      unsupported(root);
    }
    const props = root.openingElement.attributes.properties.map((attr) => [
      attr.name.text,
      expr(attr.initializer)
    ]);
    return host("window", record(props), list([child]));
  }
  function jsx(n) {
    const tag = n.openingElement ?? n,
      name = tag.tagName.text;
    const fields = [];
    let spread;
    for (const attr of tag.attributes.properties) {
      if (ts.isJsxSpreadAttribute(attr)) {
        spread = expr(attr.expression);
        continue;
      }
      const key = attr.name.text,
        v = attr.initializer;
      fields.push([
        key,
        !v
          ? boolean(c ? 1 : true)
          : ts.isJsxExpression(v) && ts.isArrowFunction(v.expression)
            ? handler(v.expression, key)
            : expr(v)
      ]);
    }
    const children = [];
    for (const child of n.children ?? []) {
      if (ts.isJsxText(child)) {
        const part = child.text
          .replace(/^\s*\n\s*/, "")
          .replace(/\s*\n\s*$/, "")
          .replace(/\s*\n\s*/g, " ");
        if (part) {
          children.push(literal(part));
        }
      } else {
        children.push(expr(child));
      }
    }
    if (cui) {
      if (name !== "main") {
        unsupported(n);
      }
      return host(name, record(fields), list(children));
    }
    // Ziran JSX always passes children as an array, including single elements.
    const content = list(children);
    if (children.length && /^[A-Z]/.test(name)) {
      fields.push(["children", content]);
    }
    let props = record(fields);
    if (spread) {
      if (spread !== "params") {
        unsupported(n);
      }
      const merge = fields.map(([key, v]) =>
        line(c ? `zx_set(params, ${literal(key)}, ${v})` : `params.${key} = ${v}`)
      );
      functions.push(
        c
          ? `static Value field_props(Value params) { ${merge.join(" ")} return params; }`
          : `local function field_props(params)\n${indent(merge.join("\n"))}\n  return params\nend`
      );
      props = "field_props(params)";
    }
    if (/^[A-Z]/.test(name)) {
      return c ? `mui(${name}, ${props})` : `mui.${name}(${props})`;
    }
    return host(name, props, content);
  }
  function stringExpression(n) {
    if (ts.isParenthesizedExpression(n)) {
      return stringExpression(n.expression);
    }
    return (
      ts.isStringLiteral(n) ||
      ts.isTemplateExpression(n) ||
      (ts.isIdentifier(n) && types.get(n.text) === "string") ||
      textSum(n)
    );
  }
  // C's zx_join requires strings, including for dynamically typed Values.
  // Convert only after evaluating a numeric subexpression such as (a + b).
  function stringPart(n) {
    const code = expr(n);
    return stringExpression(n) ? code : `zx_text(${code})`;
  }
  function textSum(n) {
    return (
      ts.isBinaryExpression(n) &&
      n.operatorToken.kind === K.PlusToken &&
      (c
        ? stringExpression(n.left) || stringExpression(n.right)
        : ts.isStringLiteral(n.left) || ts.isStringLiteral(n.right))
    );
  }
  function binary(n) {
    const op = n.operatorToken.getText(file);
    if (c && textSum(n)) {
      const parts = [];
      while (textSum(n)) {
        parts.unshift(n.right);
        n = n.left;
      }
      return `zx_join(${join([n, ...parts].map(stringPart))})`;
    }
    const a = expr(n.left),
      b = expr(n.right);
    if (op === "=") {
      return assign(a, b);
    }
    if (op === "??") {
      return c ? `(zx_truth(${a}) ? ${a} : ${value(b)})` : `(${a} or ${b})`;
    }
    if (op === "||") {
      return c
        ? `(zx_truth(${a}) ? ${a} : ${value(b)})`
        : `(${a} ~= "" and ${a} or ${b})`;
    }
    if (op === "&&") {
      return c ? boolean(`${truth(a)} && ${truth(b)}`) : `(${a} and ${b})`;
    }
    if (["===", "!=="].includes(op)) {
      if (scalar(a) && scalar(b)) {
        return boolean(`${a} ${op.slice(0, 2)} ${b}`);
      }
      return c
        ? boolean(`${op === "!==" ? "!" : ""}zx_equal(${a}, ${b})`)
        : `(${a} ${op === "!==" ? "~=" : "=="} ${b})`;
    }
    if (op === ">") {
      return boolean(`${numeric(a)} > ${numeric(b)}`);
    }
    if (textSum(n)) {
      return concat(text(a), text(b));
    }
    if (["+", "-", "/", "*", "%"].includes(op)) {
      if (c && op === "%") {
        return number(`fmod(${numeric(a)}, ${numeric(b)})`);
      }
      return number(`(${numeric(a)} ${op} ${numeric(b)})`);
    }
    unsupported(n);
  }
  function expr(n) {
    if (ts.isJsxExpression(n) || ts.isParenthesizedExpression(n)) {
      return expr(n.expression);
    }
    if (ts.isJsxElement(n) || ts.isJsxSelfClosingElement(n)) {
      return jsx(n);
    }
    if (ts.isStringLiteral(n)) {
      return literal(n.text);
    }
    if (ts.isNumericLiteral(n)) {
      return number(n.text);
    }
    if (n.kind === K.TrueKeyword || n.kind === K.FalseKeyword) {
      return boolean(c ? Number(n.kind === K.TrueKeyword) : n.kind === K.TrueKeyword);
    }
    if (n.kind === K.NullKeyword) {
      return c ? "zx_null()" : "nil";
    }
    if (ts.isIdentifier(n)) {
      if (n.text === "dark") {
        return none;
      }
      return n.text;
    }
    if (ts.isObjectLiteralExpression(n)) {
      return record(n.properties.map((p) => [p.name.text, expr(p.initializer)]));
    }
    if (ts.isArrayLiteralExpression(n)) {
      return cui && !c ? table(n.elements.map(expr)) : list(n.elements.map(expr));
    }
    if (ts.isElementAccessExpression(n)) {
      const a = expr(n.expression),
        key = expr(n.argumentExpression);
      return c ? `zx_get(${a}, ${key})` : `(${a})[${key} + 1]`;
    }
    if (ts.isPropertyAccessExpression(n)) {
      const a = expr(n.expression),
        key = n.name.text;
      if (key === "length") {
        return c
          ? number(`zx_length(${a})`)
          : ts.isCallExpression(n.expression)
            ? `(#(${a}) + 1)`
            : `#${a}`;
      }
      return c ? `zx_get(${a}, ${literal(key)})` : `${a}.${key}`;
    }
    if (ts.isTemplateExpression(n)) {
      if (c) {
        const parts = n.head.text ? [literal(n.head.text)] : [];
        for (const part of n.templateSpans) {
          parts.push(stringPart(part.expression));
          if (part.literal.text) {
            parts.push(literal(part.literal.text));
          }
        }
        return `zx_join(${join(parts)})`;
      }
      let out = n.head.text ? literal(n.head.text) : "";
      for (const part of n.templateSpans) {
        const value = text(expr(part.expression));
        out = out ? concat(out, value) : value;
        if (part.literal.text) {
          out = concat(out, literal(part.literal.text));
        }
      }
      return out;
    }
    if (ts.isBinaryExpression(n)) {
      return binary(n);
    }
    if (ts.isPrefixUnaryExpression(n)) {
      const v = expr(n.operand);
      if (n.operator === K.ExclamationToken) {
        return c ? boolean(`!${truth(v)}`) : `not ${truth(v)}`;
      }
      if (n.operator === K.MinusToken) {
        return number(`-${n.operand.text}`);
      }
    }
    if (ts.isPostfixUnaryExpression(n) && n.operator === K.PlusPlusToken) {
      const v = expr(n.operand);
      return scalar(v) ? `${v}++` : assign(v, number(`${numeric(v)} + 1`));
    }
    if (ts.isConditionalExpression(n)) {
      const test = truth(expr(n.condition)),
        yes = expr(n.whenTrue),
        no = expr(n.whenFalse);
      if (c) {
        if (scalar(yes) && scalar(no)) {
          return number(`(${test} ? ${yes} : ${no})`);
        }
        return `(${test} ? ${value(yes)} : ${value(no)})`;
      }
      if (no === "nil") {
        return `(${test} and ${yes} or false)`;
      }
      return `(${test} and ${yes} or ${no})`;
    }
    if (ts.isArrowFunction(n)) {
      return handler(n, "drawContent");
    }
    if (ts.isCallExpression(n)) {
      if (ts.isPropertyAccessExpression(n.expression)) {
        return method(n);
      }
      const methodName = n.expression.text;
      if (methodName === "dark") {
        return boolean(c ? 0 : false);
      }
      const args = n.arguments.map(expr);
      if (setters.has(methodName)) {
        return assign(setters.get(methodName), args[0]);
      }
      if (methodName === "Number") {
        return c ? numeric(args[0]) : `tonumber(${args[0]})`;
      }
      if (!cui) {
        unsupported(n);
      }
      if (methodName === "view" && args.at(-1) === none) {
        args.pop();
      }
      return c
        ? `cui(${methodName}, ${join(args)})`
        : `cui.${methodName}(${join(args)})`;
    }
    unsupported(n);
  }
  function stmt(n) {
    if (ts.isReturnStatement(n)) {
      return line(`return ${expr(n.expression)}`);
    }
    if (ts.isExpressionStatement(n)) {
      return line(expr(n.expression));
    }
    if (ts.isVariableStatement(n)) {
      const d = n.declarationList.declarations[0];
      const initial = expr(d.initializer);
      if (scalar(initial)) {
        types.set(d.name.text, "number");
        return line(`double ${d.name.text} = ${initial}`);
      }
      return line(`${c ? "Value" : "local"} ${d.name.text} = ${value(initial)}`);
    }
    if (ts.isIfStatement(n) && !n.elseStatement) {
      const test = truth(expr(n.expression));
      const contents = indent(n.thenStatement.statements.map(stmt).join("\n"));
      return c ? `if (${test}) {\n${contents}\n}` : `if ${test} then\n${contents}\nend`;
    }
    if (ts.isForStatement(n) && view.name.text === "Wave") {
      if (
        n.statement.statements[0].getText(file) !==
        "samples[i] = Math.sin((i / 120) * cycles * Math.PI * 2);"
      ) {
        unsupported(n);
      }
      return c
        ? `for (int i = 0; i <= 120; i++) { double angle = i * cycles * 6.283185307179586 / 120; zx_set(samples, i, sin(angle)); }`
        : `for i = 0, 120 do\n  samples[i + 1] = math.sin(i / 120 * cycles * math.pi * 2)\nend`;
    }
    unsupported(n);
  }
  for (const n of view.body.statements) {
    if (ts.isFunctionDeclaration(n)) {
      handler(n, n.name.text);
      continue;
    }
    if (ts.isVariableStatement(n)) {
      const d = n.declarationList.declarations[0];
      const state = ts.isArrayBindingPattern(d.name);
      if (!state && !cui) {
        body.push(stmt(n));
        continue;
      }
      const name = state ? d.name.elements[0].name.text : d.name.text;
      const initNode = state ? d.initializer.arguments[0] : d.initializer;
      if (state) {
        setters.set(d.name.elements[1].name.text, name);
      }
      types.set(
        name,
        ts.isStringLiteral(initNode)
          ? "string"
          : ts.isNumericLiteral(initNode)
            ? "number"
            : "value"
      );
      if (c) {
        globals.push(`static ${scalar(name) ? "double" : "Value"} ${name};`);
      }
      init.push(line((c ? "" : "local ") + assign(name, expr(initNode))));
      continue;
    }
    if (cui && ts.isReturnStatement(n)) {
      body.push(line("return " + windowRoot(expr(n.expression))));
    } else {
      body.push(stmt(n));
    }
  }
  if (!c) {
    const start = [
      "--!view",
      cui
        ? 'local cui = require("ziran/cui/cui")'
        : `local mui = require("../../modules/mui/material")\nlocal react = require("../../modules/react")\nrequire("./${css}")`
    ];
    if (!cui) {
      functions.push(`local function render()\n${indent(body.join("\n"))}\nend`);
      body.splice(
        0,
        body.length,
        "return " +
          windowRoot(
            'react.createElement("main", table.torecord { className = "mui preview" }, react.createRoot(render))'
          )
      );
    }
    return (
      [...start, "", ...init, "", ...functions, "", ...body]
        .join("\n")
        .replace(/\n{3,}/g, "\n\n") + "\n"
    );
  }
  const includes = ["#include <zx.h>"];
  if (cui) {
    includes.push(
      '#define cui(name, ...) zx_call(zx_import("ziran/cui/cui", #name), __VA_ARGS__)'
    );
    includes.push(
      '#define html(tagName, attributes, content) zx_props("tag", tagName, "props", attributes, "children", content)'
    );
  } else {
    includes.push(
      '#define mui(name, props) zx_call(zx_import("../../modules/mui/material", #name), props)',
      '#define react(name) zx_import("../../modules/react", #name)',
      "#define html(tag, props, children) zx_call(react(createElement), tag, props, children)"
    );
    init.unshift(`zx_load("./${css}");`);
    functions.push(`static Value render(void) {\n${body.join("\n")}\n}`);
    body.splice(
      0,
      body.length,
      `Value root = zx_call(react(createRoot), render);`,
      line(
        "return " +
          windowRoot('html("main", zx_props("className", "mui preview"), root)')
      )
    );
  }
  const code = [
    ...includes,
    "",
    ...globals,
    "",
    ...functions,
    "",
    "Value zx_view(void) {",
    ...init,
    ...body,
    "}"
  ].join("\n");
  return (/\b(floor|sin|fmod)\(/.test(code) ? "#include <math.h>\n" : "") + code + "\n";
}

// The JavaScript entry is the TSX entry without its types. The compiler drops
// blank lines between statements, so mark them and restore them afterwards.
const blank = "/*:blank:*/";
const style = await prettier.resolveConfig(import.meta.filename);

async function javascript(source) {
  const output = ts.transpileModule(source.replace(/\n\n(?=\S)/g, `\n${blank}\n`), {
    fileName: "example.tsx",
    compilerOptions: {
      target: ts.ScriptTarget.ESNext,
      module: ts.ModuleKind.ESNext,
      jsx: ts.JsxEmit.Preserve,
      verbatimModuleSyntax: true
    }
  }).outputText;
  const text = await prettier.format(output, { ...style, parser: "babel" });
  return text.replaceAll(blank + "\n", "\n").replace(/\n{3,}/g, "\n\n");
}

const entries = {};
for (const [name, source] of Object.entries(cli.sources)) {
  const css = name === "Showcase" ? "showcase.css" : "preview.css";
  entries[name] = {
    js: await javascript(source),
    lua: example(source, cli.library, "lua", css),
    c: example(source, cli.library, "c", css)
  };
}
process.stdout.write(JSON.stringify(entries));
