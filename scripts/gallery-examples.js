// Emit copyable entry files from the small set of constructs in the galleries.
// This is a documentation generator. Fail on new syntax so examples cannot drift
// silently from the live TSX. All three entries call the same installed modules.
import ts from "typescript";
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
  const literal = (s) => (c ? `zxv_string(${q(s)})` : q(s));
  const number = (s) => (c ? `zxv_number(${s})` : String(s));
  const boolean = (s) => (c ? `zxv_boolean(${s})` : String(s));
  const none = c ? "zxv_undefined()" : "nil";
  const truth = (s) =>
    c
      ? `zxv_truth(${s})`
      : types.get(s) === "string"
        ? `(${s} ~= "")`
        : types.get(s) === "number"
          ? `(${s} ~= 0)`
          : s;
  const numeric = (s) => (c ? `zxv_as_number(${s})` : s);
  const text = (s) => (c ? `zxv_to_string(${s})` : `tostring(${s})`);
  const concat = (a, b) => (c ? `zxv_concat(${a}, ${b})` : `${a} .. ${b}`);
  const access = (a, i) => `zxv_get(${a}, ${number(i)})`;
  const line = (s) => s + (c ? ";" : "");
  const bind = (name) => (c ? `zxv_bind(${name}, zxv_undefined())` : name);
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
        ? `zxv_record(${join(entries.flatMap(([k, v]) => [q(k), v]))})`
        : "zxv_object()";
    }
    return `table.torecord ${table(entries.map(([k, v]) => `${/^[A-Za-z_]\w*$/.test(k) && !luaKeywords.has(k) ? k : `[${q(k)}]`} = ${v}`))}`;
  }
  function list(values) {
    if (c) {
      return values.length ? `zxv_list(${join(values)})` : "zxv_array()";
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
          ? `static zx_value render_row(zx_value size) { return ${expr(row.body)}; }`
          : `local function render_row(size)\n  return ${indent(expr(row.body)).trimStart()}\nend`
      );
      return list(
        [0, 1].map(
          (i) =>
            `render_row(${c ? `zxv_get(sizes, zxv_number(${index} + ${i}))` : `sizes[${index} + ${i + 1}]`})`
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
        ? `zxv_method1(${receiver}, "push", ${args[0]})`
        : `table.insert(${receiver}, ${args[0]})`;
    }
    if (name === "slice" && n.arguments[0].getText(file) === "-23") {
      return c
        ? `zxv_method1(${receiver}, "slice", zxv_number(-23))`
        : `{unpack(${receiver}, math.max(1, #${receiver} - 22))}`;
    }
    if (name === "split" && n.arguments[0].text === "\n") {
      return c
        ? `zxv_method1(${receiver}, "split", zxv_string("\\n"))`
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
    if (c) {
      params.forEach((p, i) => {
        if (p !== "_") {
          lines.push(`zx_value ${p} = ${access("args", i)};`);
        }
      });
    }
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
    if (c && !lines.at(-1)?.startsWith("return ")) {
      lines.push("return zxv_undefined();");
    }
    if (!c && ts.isArrowFunction(n)) {
      return `function(${join(params)})\n${indent(lines.join("\n"))}\nend`;
    }
    functions.push(
      c
        ? `static zx_value ${name}(zx_value context, zx_value args) {\n${lines.join("\n")}\n}`
        : `local function ${name}(${join(params)})\n${indent(lines.join("\n"))}\nend`
    );
    return bind(name);
  }
  function host(tag, props, children) {
    if (cui) {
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
        line(c ? `zxv_set(params, ${literal(key)}, ${v})` : `params.${key} = ${v}`)
      );
      functions.push(
        c
          ? `static zx_value field_props(zx_value params) { ${merge.join(" ")} return params; }`
          : `local function field_props(params)\n${indent(merge.join("\n"))}\n  return params\nend`
      );
      props = "field_props(params)";
    }
    if (/^[A-Z]/.test(name)) {
      return c ? `mui(${name}, ${props})` : `mui.${name}(${props})`;
    }
    return host(name, props, content);
  }
  function binary(n) {
    const op = n.operatorToken.getText(file);
    const a = expr(n.left),
      b = expr(n.right);
    if (op === "=") {
      return `${a} = ${b}`;
    }
    if (op === "??") {
      return c ? `(zxv_truth(${a}) ? ${a} : ${b})` : `(${a} or ${b})`;
    }
    if (op === "||") {
      return c ? `(zxv_truth(${a}) ? ${a} : ${b})` : `(${a} ~= "" and ${a} or ${b})`;
    }
    if (op === "&&") {
      return c ? boolean(`${truth(a)} && ${truth(b)}`) : `(${a} and ${b})`;
    }
    if (["===", "!=="].includes(op)) {
      return c
        ? boolean(`${op === "!==" ? "!" : ""}zxv_equal(${a}, ${b})`)
        : `(${a} ${op === "!==" ? "~=" : "=="} ${b})`;
    }
    if (op === ">") {
      return boolean(`${numeric(a)} > ${numeric(b)}`);
    }
    if (op === "+" && (ts.isStringLiteral(n.left) || ts.isStringLiteral(n.right))) {
      return concat(text(a), text(b));
    }
    if (["+", "-", "/", "*", "%"].includes(op)) {
      const arithmetic = `${numeric(a)} ${op} ${numeric(b)}`;
      return c
        ? number(op === "%" ? `fmod(${numeric(a)}, ${numeric(b)})` : arithmetic)
        : `(${arithmetic})`;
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
      return c ? "zxv_null()" : "nil";
    }
    if (ts.isIdentifier(n)) {
      if (n.text === "dark") {
        return none;
      }
      return callbacks.has(n.text) ? bind(n.text) : n.text;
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
      return c ? `zxv_get(${a}, ${key})` : `(${a})[${key} + 1]`;
    }
    if (ts.isPropertyAccessExpression(n)) {
      const a = expr(n.expression),
        key = n.name.text;
      if (key === "length") {
        return c
          ? number(`zxv_length(${a})`)
          : ts.isCallExpression(n.expression)
            ? `(#(${a}) + 1)`
            : `#${a}`;
      }
      return c ? `zxv_get(${a}, ${literal(key)})` : `${a}.${key}`;
    }
    if (ts.isTemplateExpression(n)) {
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
      return `${v} = ${number(`${numeric(v)} + 1`)}`;
    }
    if (ts.isConditionalExpression(n)) {
      const test = truth(expr(n.condition)),
        yes = expr(n.whenTrue),
        no = expr(n.whenFalse);
      if (c) {
        return `(${test} ? ${yes} : ${no})`;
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
        return `${setters.get(methodName)} = ${args[0]}`;
      }
      if (methodName === "Number") {
        return c ? number(numeric(args[0])) : `tonumber(${args[0]})`;
      }
      if (!cui) {
        unsupported(n);
      }
      if (methodName === "view" && args.at(-1) === none) {
        args.pop();
      }
      return c
        ? `zxv_invoke(CUI(${methodName}), ${join(args)})`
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
      return line(
        `${c ? "zx_value" : "local"} ${d.name.text} = ${expr(d.initializer)}`
      );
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
        ? `for (int i = 0; i <= 120; i++) { double angle = i * zxv_as_number(cycles) * 6.283185307179586 / 120; zxv_set(samples, zxv_number(i), zxv_number(sin(angle))); }`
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
        globals.push(`static zx_value ${name};`);
      }
      init.push(line(`${c ? "" : "local "}${name} = ${expr(initNode)}`));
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
  const includes = ["#include <ziran_value.h>"];
  if (cui) {
    includes.push('#define CUI(name) zxv_import("ziran/cui/cui", #name)');
  } else {
    includes.push(
      '#define mui(name, props) zxv_call1(zxv_import("../../modules/mui/material", #name), props)',
      '#define react(name) zxv_import("../../modules/react", #name)',
      "#define html(tag, props, children) zxv_call3(react(createElement), zxv_string(tag), props, children)"
    );
    init.unshift(`zxv_load("./${css}");`);
    functions.push(
      `static zx_value render(zx_value context, zx_value args) {\n${body.join("\n")}\n}`
    );
    body.splice(
      0,
      body.length,
      `zx_value root = zxv_call1(react(createRoot), zxv_bind(render, zxv_undefined()));`,
      line(
        "return " +
          windowRoot(
            'html("main", zxv_record("className", zxv_string("mui preview")), root)'
          )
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
    "zx_value zx_view(void) {",
    ...init,
    ...body,
    "}"
  ].join("\n");
  return (/\b(floor|sin|fmod)\(/.test(code) ? "#include <math.h>\n" : "") + code + "\n";
}

const entries = {};
for (const [name, source] of Object.entries(cli.sources)) {
  const css = name === "Showcase" ? "showcase.css" : "preview.css";
  entries[name] = {
    lua: example(source, cli.library, "lua", css),
    c: example(source, cli.library, "c", css)
  };
}
process.stdout.write(JSON.stringify(entries));
