// A probe describes calls, not expected values. Emit direct public API calls
// in each source language. Only the two upstream implementations supply values.
export type Language = "ts" | "c" | "lua" | "browser" | "headless";
type Expression = { source: (lang: Language) => string };
export type Probe = {
  name: string;
  browser: boolean;
  features: string[][];
  body: string;
};

export function probes(lang: Language, inventory: { id: string; category: string }[]) {
  const c = lang === "c",
    lua = lang === "lua",
    ref = lang === "browser" || lang === "headless";
  const out: Probe[] = [];
  const group = (category: string) =>
    inventory
      .filter((f) => f.category === category)
      .map((f) => f.id.split(".").slice(1).join("."));
  const raw = (value: string): Expression => ({ source: () => value });
  const key = (v: string) =>
    JSON.stringify(v).replace(/\\u00([0-9a-f]{2})/g, c ? '\\x$1""' : "\\x$1");
  function expr(v: any): string {
    if (v && typeof v.source === "function") {
      return v.source(lang);
    }
    if (v === null) {
      return c ? "zxv_null()" : lua ? "nil" : "null";
    }
    if (typeof v === "string") {
      return c ? `zxv_string(${key(v)})` : key(v);
    }
    if (typeof v === "boolean") {
      return c ? `zxv_boolean(${+v})` : String(v);
    }
    if (typeof v === "number") {
      return c ? `zxv_number(${v})` : String(v);
    }
    if (Array.isArray(v)) {
      const args = v.map(expr).join(",");
      return c
        ? v.length
          ? `zxv_list(${args})`
          : "zxv_array()"
        : lua
          ? `table.array(${args})`
          : `[${args}]`;
    }
    const fields = Object.entries(v)
      .map(([k, x]) =>
        c
          ? `${key(k)},${expr(x)}`
          : lua
            ? `[${key(k)}]=${expr(x)}`
            : `${key(k)}:${expr(x)}`
      )
      .join(",");
    return c
      ? fields
        ? `zxv_record(${fields})`
        : "zxv_object()"
      : lua
        ? `table.torecord({${fields}})`
        : `{${fields}}`;
  }
  function get(v: Expression, ...parts: string[]) {
    let code = expr(v);
    for (const name of parts) {
      code = c
        ? `zxv_get(${code},zxv_string(${key(name)}))`
        : lua && name === "end"
          ? `${code}["end"]`
          : `${code}.${name}`;
    }
    return raw(code);
  }
  const at = (path: string) => {
    const [first, ...rest] = path.split(".");
    return get(raw(first), ...rest);
  };
  function call(path: string, ...args: any[]) {
    const fn = expr(at(path)),
      values = args.map(expr);
    return raw(
      c
        ? `zxv_call${args.length}(${[fn, ...values].join(",")})`
        : `${fn}(${values.join(",")})`
    );
  }
  const equal = (a: Expression, b: any) =>
    raw(
      c
        ? `zxv_boolean(zxv_equal(${expr(a)},${expr(b)}))`
        : `(${expr(a)}${lua ? "==" : "==="}${expr(b)})`
    );
  const exists = (a: Expression) =>
    raw(
      c
        ? `zxv_boolean(zxv_truth(${expr(a)}))`
        : lua
          ? `(${expr(a)} ~= nil)`
          : `Boolean(${expr(a)})`
    );
  const callback = (name: string, take = "seen", answer: any = true) => {
    const field =
      take === "seen"
        ? expr(true)
        : take === "args"
          ? c
            ? "args"
            : lua
              ? "table.array(value, second)"
              : "[value,second]"
          : expr(at(take));
    if (c) {
      return raw(
        `zxv_bind(capture,zxv_list(log,${expr(name)},${expr(take)},${expr(answer)}))`
      );
    }
    return raw(
      lua
        ? `function(value,second) log.${name}=${field} return ${expr(answer)} end`
        : `(...args${ref ? "" : ":any[]"})=>{const value=args[0],second=args[1];log.${name}=${field};return ${expr(answer)}}`
    );
  };
  let lines: string[] = [],
    features: string[][] = [],
    name = "",
    browser = false;
  function statement(code: string) {
    lines.push(code + (lua ? "" : ";"));
  }
  function assign(id: string, x: Expression) {
    statement(
      `${c ? "zx_value " : lua ? "local " : "const "}${id}${lang === "ts" ? ":any" : ""}=${expr(x)}`
    );
  }
  function set(path: string, x: any) {
    const parts = path.split("."),
      last = parts.pop()!;
    statement(
      c
        ? `zxv_set(${expr(at(parts.join(".")))},${expr(last)},${expr(x)})`
        : `${path}=${expr(x)}`
    );
  }
  function run(path: string, ...args: any[]) {
    statement(expr(call(path, ...args)));
  }
  function start(label: string, opts: any = {}, ui = false) {
    name = label;
    browser = ui;
    features = [];
    lines = [];
    assign("log", raw(expr({})));
    const config = expr({ allowProposedApi: true, cols: 12, rows: 4, ...opts });
    assign(
      "t",
      raw(
        c
          ? `zxv_call1(constructor,${config})`
          : lua
            ? `api.Terminal(${config})`
            : `new Terminal(${config})`
      )
    );
    if (ui) {
      if (ref) {
        statement("t.open(document.body)");
        statement("await frame()");
      } else {
        run("t.open");
      }
    }
  }
  function write(data: string | number[], ln = false) {
    const method = ln ? "writeln" : "write";
    if (ref) {
      statement(
        `await new Promise(done=>t.${method}(${Array.isArray(data) ? `new Uint8Array(${expr(data)})` : expr(data)},done))`
      );
    } else {
      run("t." + method, data);
    }
  }
  function check(ids: string | string[], ...values: any[]) {
    const list = Array.isArray(ids) ? ids : [ids];
    features.push(list);
    const code = expr(values);
    statement(
      ref
        ? `output.push(${code})`
        : c
          ? `zxv_print(zxv_json_stringify(${code}))`
          : lua
            ? `observer.output(${code})`
            : `print(JSON.stringify(${code}))`
    );
  }
  function finish(dispose = true) {
    if (dispose) {
      run("t.dispose");
    }
    if (ref && browser) {
      statement("document.body.replaceChildren()");
    }
    out.push({ name, browser, features, body: lines.join("\n") });
  }
  const line = (y: number) => call("t.buffer.active.getLine", y);
  const text = () => call("row.translateToString", true);
  const active = (prop: string) => at("t.buffer.active." + prop);
  const log = (prop: string) => at("log." + prop);
  const listen = (event: string, take = "seen", answer: any = true) =>
    run("t." + event, callback(event, take, answer));
  const keys = (category: string, names: string[]) =>
    names.map((k) => category + "." + k);
  start("constructor", { cols: 17, rows: 5 }, true);
  check(
    [
      "Terminal.constructor",
      "Terminal.cols",
      "Terminal.rows",
      "ITerminalInitOnlyOptions.cols",
      "ITerminalInitOnlyOptions.rows"
    ],
    at("t.cols"),
    at("t.rows")
  );
  check(
    [
      "Terminal.strings",
      "ILocalizableStrings.promptLabel",
      "ILocalizableStrings.tooMuchOutput"
    ],
    at((lua ? "api" : c ? "constructor" : "Terminal") + ".strings.promptLabel"),
    at((lua ? "api" : c ? "constructor" : "Terminal") + ".strings.tooMuchOutput")
  );
  finish();
  const options: any = {
    allowTransparency: true,
    altClickMovesCursor: false,
    convertEol: true,
    cursorBlink: true,
    cursorStyle: "bar",
    cursorWidth: 3,
    cursorInactiveStyle: "none",
    customGlyphs: false,
    disableStdin: true,
    documentOverride: null,
    drawBoldTextInBrightColors: false,
    fastScrollModifier: "ctrl",
    fastScrollSensitivity: 3,
    fontSize: 17,
    fontFamily: "monospace",
    fontWeight: 500,
    fontWeightBold: "800",
    ignoreBracketedPasteMode: true,
    letterSpacing: 1,
    lineHeight: 1.2,
    linkHandler: null,
    logLevel: "off",
    logger: null,
    macOptionIsMeta: true,
    macOptionClickForcesSelection: true,
    minimumContrastRatio: 3.5,
    reflowCursorLine: true,
    rescaleOverlappingGlyphs: true,
    rightClickSelectsWord: true,
    screenReaderMode: true,
    scrollback: 75,
    scrollOnEraseInDisplay: true,
    scrollOnUserInput: false,
    scrollSensitivity: 3,
    smoothScrollDuration: 120,
    tabStopWidth: 4,
    wordSeparator: "|",
    windowsMode: false
  };
  start("options", options);
  for (const prop of ["allowProposedApi", ...Object.keys(options)]) {
    const ids = ["ITerminalOptions." + prop];
    if (prop === "fontWeight") {
      ids.push("Types.FontWeight");
    }
    if (prop === "logLevel") {
      ids.push("Types.LogLevel");
    }
    check(ids, at("t.options." + prop));
  }
  listen("onData", "value");
  run("t.input", "ignored");
  write("ab\nX\tY");
  assign("row", line(1));
  check(
    [
      "Terminal.options",
      "ITerminalOptions.convertEol",
      "ITerminalOptions.tabStopWidth",
      "ITerminalOptions.disableStdin"
    ],
    text(),
    exists(log("onData"))
  );
  finish();
  const theme = Object.fromEntries(
    group("ITheme").map((k, i) => [
      k,
      k === "extendedAnsi"
        ? ["#223344", "#8899aa"]
        : "#" + (0x102030 + 0x10101 * i).toString(16)
    ])
  );
  const nested: any = {
    theme,
    windowOptions: Object.fromEntries(group("IWindowOptions").map((k) => [k, true])),
    windowsPty: { backend: "conpty", buildNumber: 22300 },
    overviewRuler: { width: 9, showTopBorder: true, showBottomBorder: true }
  };
  for (const [prop, category] of Object.entries({
    theme: "ITheme",
    windowOptions: "IWindowOptions",
    windowsPty: "IWindowsPty",
    overviewRuler: "IOverviewRulerOptions"
  })) {
    start(prop, { [prop]: nested[prop] });
    for (const k of group(category)) {
      check(
        [category + "." + k, "ITerminalOptions." + prop],
        at("t.options." + prop + "." + k)
      );
    }
    finish();
  }
  start("stream");
  for (const k of ["onBell", "onCursorMove", "onWriteParsed", "onLineFeed"]) {
    listen(k);
  }
  listen("onTitleChange", "value");
  listen("onData", "value");
  write("A\x07\x1b]2;paper");
  write(" plane\x07");
  write([0xe7, 0x95]);
  write([0x8c, 0x65, 0xcc, 0x81]);
  write("!", true);
  assign("row", line(0));
  check(
    [
      "Terminal.write",
      "Terminal.writeln",
      "Terminal.buffer",
      "IBuffer.getLine",
      "IBufferNamespace.active",
      "IBufferLine.translateToString",
      "IBufferLine.length"
    ],
    text(),
    call("row.translateToString", false, 1, 5),
    at("row.length")
  );
  for (const k of [
    "onBell",
    "onCursorMove",
    "onWriteParsed",
    "onLineFeed",
    "onTitleChange"
  ]) {
    check("Terminal." + k, log(k));
  }
  run("t.input", "user text");
  check(["Terminal.input", "Terminal.onData", "IEvent.subscribe"], log("onData"));
  listen("onResize", "value");
  run("t.resize", 15, 7);
  check(
    ["Terminal.resize", "Terminal.onResize"],
    log("onResize"),
    at("t.cols"),
    at("t.rows")
  );
  finish();
  for (const [name, seq] of Object.entries({
    attributes: "\x1b[1;2;3;4;5;7;8;9;53;31;44mA",
    rgb: "\x1b[38;2;12;34;56;48;2;200;100;9mB",
    palette: "\x1b[38;5;7;48;5;220mC",
    plain: "a\u0301",
    wide: "界"
  })) {
    start(name);
    write(seq);
    assign("row", line(0));
    assign("blank", call("t.buffer.active.getNullCell"));
    check(
      "IBuffer.getNullCell",
      call("blank.getWidth"),
      call("blank.getCode"),
      call("blank.getChars")
    );
    assign("cell", call("row.getCell", 0, at("blank")));
    check("IBufferLine.getCell", equal(at("cell"), at("blank")), call("cell.getChars"));
    for (const k of group("IBufferCell")) {
      check("IBufferCell." + k, call("cell." + k));
    }
    if (name === "wide") {
      assign("tail", call("row.getCell", 1));
      check("IBufferCell.getWidth", call("tail.getWidth"), call("tail.getChars"));
    }
    finish();
  }
  start("buffers");
  run("t.buffer.onBufferChange", callback("change", "value.type"));
  write("abcdefghijklm");
  assign("row", line(1));
  check("IBufferLine.isWrapped", at("row.isWrapped"), text());
  write("\x1b[?1049hALT");
  check(
    ["IBufferNamespace.alternate", "IBufferNamespace.onBufferChange"],
    active("type"),
    at("t.buffer.alternate.length"),
    log("change")
  );
  assign("saved", call("t.buffer.normal.getLine", 0));
  check("IBufferNamespace.normal", call("saved.translateToString", true));
  write("\x1b[?1049l");
  check("IBuffer.type", active("type"), log("change"));
  finish();
  start("modes");
  write("\x1b[?1;6;45;1003;1004;2004;2026h\x1b[?7l\x1b[4h\x1b=");
  for (const k of group("IModes")) {
    check(["IModes." + k, "Terminal.modes"], at("t.modes." + k));
  }
  run("t.reset");
  check(
    "Terminal.reset",
    active("cursorX"),
    at("t.modes.wraparoundMode"),
    at("t.modes.insertMode")
  );
  finish();
  start("history", { scrollback: 12 });
  listen("onScroll", "value");
  write("one\r\ntwo\r\nthree\r\nfour\r\nfive\r\nsix\r\nseven\r\neight\r\nnine");
  for (const k of ["cursorX", "cursorY", "baseY", "viewportY", "length"]) {
    check("IBuffer." + k, active(k));
  }
  for (const [method, n] of [
    ["scrollToTop", null],
    ["scrollPages", 1],
    ["scrollLines", -1],
    ["scrollToLine", 4],
    ["scrollToBottom", null]
  ] as const) {
    run("t." + method, ...(n === null ? [] : [n]));
    check(
      ["Terminal." + method, "Terminal.onScroll"],
      active("viewportY"),
      log("onScroll")
    );
  }
  run("t.clear");
  assign("row", line(0));
  check(
    "Terminal.clear",
    text(),
    active("cursorX"),
    active("cursorY"),
    active("baseY")
  );
  finish();
  start("markers", { scrollback: 1 });
  write("first");
  assign("mark", call("t.registerMarker"));
  run("mark.onDispose", callback("disposed"));
  assign("other", call("t.registerMarker", 1));
  check(
    ["IMarker.id", "IMarker.line", "Terminal.markers", "Terminal.registerMarker"],
    equal(at("mark.id"), at("other.id")),
    at("mark.line"),
    at("other.line"),
    lua ? raw("#t.markers") : at("t.markers.length")
  );
  write("\r\n2\r\n3\r\n4\r\n5\r\n6");
  check(
    ["IDisposableWithEvent.onDispose", "IDisposableWithEvent.isDisposed"],
    log("disposed"),
    at("mark.isDisposed"),
    at("mark.line"),
    at("other.line")
  );
  finish();
  start("parser");
  assign(
    "sub",
    call(
      "t.parser.registerCsiHandler",
      { prefix: "?", intermediates: "$", final: "z" },
      callback("csi", "value")
    )
  );
  run("t.parser.registerOscHandler", 777, callback("osc", "value"));
  run(
    "t.parser.registerDcsHandler",
    { intermediates: "+", final: "z" },
    callback("dcs", "args")
  );
  run(
    "t.parser.registerEscHandler",
    { intermediates: "#", final: "9" },
    callback("esc")
  );
  write("\x1b[?22;4:3;7$z\x1b]777;abc");
  write("de\x07\x1bP3;2+zpayload\x1b\\\x1b#9");
  run("sub.dispose");
  write("\x1b[?55$z");
  check(
    [
      "IParser.registerCsiHandler",
      "Terminal.parser",
      "IDisposable.dispose",
      ...keys("IFunctionIdentifier", group("IFunctionIdentifier"))
    ],
    log("csi")
  );
  for (const k of ["Esc", "Osc", "Dcs"]) {
    check("IParser.register" + k + "Handler", log(k.toLowerCase()));
  }
  finish();
  start("addon");
  run("t.loadAddon", {
    activate: callback("activated", "value.cols"),
    dispose: callback("disposed")
  });
  check(["Terminal.loadAddon", "ITerminalAddon.activate"], log("activated"));
  run("t.dispose");
  check("Terminal.dispose", log("disposed"));
  finish(false);
  start("unicode");
  run("t.unicode.register", {
    version: "double",
    wcwidth: callback("width", "value", 2),
    charProperties: callback("props", "value", 4)
  });
  set("t.unicode.activeVersion", "double");
  write("A");
  check(
    [
      "Terminal.unicode",
      "IUnicodeHandling.versions",
      "IUnicodeHandling.activeVersion",
      "IUnicodeHandling.register",
      "IUnicodeVersionProvider.version"
    ],
    at("t.unicode.versions"),
    at("t.unicode.activeVersion")
  );
  check(
    ["IUnicodeVersionProvider.charProperties", "IUnicodeVersionProvider.wcwidth"],
    log("props"),
    active("cursorX")
  );
  finish();
  start("selection", {}, true);
  listen("onSelectionChange");
  write("alpha beta\r\nsecond\r\nthird\r\nfourth");
  run("t.select", 2, 0, 6);
  check(
    [
      "Terminal.select",
      "Terminal.hasSelection",
      "Terminal.getSelection",
      "Terminal.onSelectionChange"
    ],
    call("t.hasSelection"),
    call("t.getSelection"),
    log("onSelectionChange")
  );
  check(
    [
      "Terminal.getSelectionPosition",
      "IBufferRange.start",
      "IBufferRange.end",
      "IBufferCellPosition.x",
      "IBufferCellPosition.y"
    ],
    call("t.getSelectionPosition")
  );
  run("t.select", 1, 2, 3);
  assign("range", call("t.getSelectionPosition"));
  check(
    [
      "IViewportRange.start",
      "IViewportRange.end",
      "IViewportRangePosition.x",
      "IViewportRangePosition.y"
    ],
    at("range.start.x"),
    at("range.start.y"),
    at("range.end.x"),
    at("range.end.y")
  );
  run("t.selectLines", 1, 2);
  check("Terminal.selectLines", call("t.getSelection"));
  run("t.selectAll");
  check("Terminal.selectAll", call("t.getSelection"));
  run("t.clearSelection");
  check("Terminal.clearSelection", call("t.hasSelection"), call("t.getSelection"));
  finish();
  start("paste", {}, true);
  listen("onData", "value");
  write("\x1b[?2004h");
  run("t.paste", "a\r\nb\nc");
  check("Terminal.paste", log("onData"));
  set("t.options.ignoreBracketedPasteMode", true);
  run("t.paste", "x\ny");
  check("ITerminalOptions.ignoreBracketedPasteMode", log("onData"));
  finish();
  start("render", {}, true);
  check(
    ["Terminal.open", "Terminal.element", "Terminal.textarea"],
    exists(at("t.element")),
    exists(at("t.textarea"))
  );
  listen("onRender", "value");
  assign(
    "joiner",
    call("t.registerCharacterJoiner", callback("joined", "value", [[0, 2]]))
  );
  write("fi");
  run("t.refresh", 0, 3);
  if (ref) {
    statement("await frame()");
  }
  check(["Terminal.refresh", "Terminal.onRender"], log("onRender"));
  check("Terminal.registerCharacterJoiner", log("joined"));
  check(
    "Terminal.deregisterCharacterJoiner",
    call("t.deregisterCharacterJoiner", at("joiner"))
  );
  run("t.clearTextureAtlas");
  assign("row", line(0));
  check("Terminal.clearTextureAtlas", text());
  listen("onData", "value");
  write("\x1b[?1004h");
  run("t.focus");
  check("Terminal.focus", log("onData"));
  run("t.blur");
  check("Terminal.blur", log("onData"));
  finish();
  start("decoration", {}, true);
  assign("mark", call("t.registerMarker"));
  const decor = {
    marker: at("mark"),
    anchor: "right",
    x: 1,
    width: 3,
    height: 2,
    backgroundColor: "#003344",
    foregroundColor: "#ffffff",
    layer: "top",
    overviewRulerOptions: { color: "#006699", position: "left" }
  };
  assign("dec", call("t.registerDecoration", decor));
  run("dec.onRender", callback("painted"));
  write("one");
  if (ref) {
    statement("await frame()");
  }
  check(
    ["Terminal.registerDecoration", "IDecoration.marker", "IDecorationOptions.marker"],
    equal(at("dec.marker"), at("mark"))
  );
  for (const prop of Object.keys(decor).slice(1)) {
    check(
      ["IDecorationOptions." + prop, "IDecoration.options"],
      at("dec.options." + prop)
    );
  }
  for (const prop of ["color", "position"]) {
    check(
      "IDecorationOverviewRulerOptions." + prop,
      at("dec.options.overviewRulerOptions." + prop)
    );
  }
  check(
    ["IDecoration.element", "IDecoration.onRender"],
    exists(at("dec.element")),
    log("painted")
  );
  run("mark.dispose");
  check("Terminal.registerDecoration", at("dec.isDisposed"));
  finish();
  start("keyboard", {}, true);
  listen("onKey", "value.key");
  listen("onData", "value");
  listen("onBinary", "value");
  run("t.attachCustomKeyEventHandler", callback("key", "value.key", true));
  run("t.attachCustomWheelEventHandler", callback("wheel", "value.deltaY", false));
  if (ref) {
    statement(
      `t.textarea.dispatchEvent(new KeyboardEvent('keydown',{key:'Enter',keyCode:13,bubbles:true,cancelable:true}))`
    );
    statement(
      `t.element.querySelector('.xterm-screen').dispatchEvent(new WheelEvent('wheel',{deltaY:40,bubbles:true,cancelable:true}))`
    );
  } else {
    run("t.element.props.onKeyDown", { key: "Enter" });
    run("t.element.props.onWheel", { deltaY: 40 });
  }
  check(
    ["Terminal.onKey", "Terminal.attachCustomKeyEventHandler"],
    log("key"),
    log("onKey"),
    log("onData")
  );
  check("Terminal.attachCustomWheelEventHandler", log("wheel"));
  write("\x1b[?1000h");
  if (ref) {
    statement(`mouse(t,'mousedown',0,0)`);
  } else {
    run("t.element.props.onPointerDown", { column: 0, row: 0, button: 0 });
  }
  check("Terminal.onBinary", log("onBinary"));
  finish();
  start("providers", {}, true);
  assign(
    "provider",
    call("t.registerLinkProvider", { provideLinks: callback("line", "value") })
  );
  write("example");
  if (ref) {
    statement(`mouse(t,'mousemove',1,0)`);
    statement("await frame()");
  } else {
    run("t.element.props.onPointerMove", { column: 1, row: 0 });
  }
  check(["Terminal.registerLinkProvider", "ILinkProvider.provideLinks"], log("line"));
  run("provider.dispose");
  finish();
  start("logger", {
    logLevel: "trace",
    logger: Object.fromEntries(
      group("ILogger").map((level) => [
        level,
        callback(level, level === "trace" ? "args" : "value")
      ])
    )
  });
  write("print");
  check(
    ["ILogger.debug", "ILogger.trace", "ITerminalOptions.logger"],
    log("debug"),
    log("trace")
  );
  run("t.input", "XYZ");
  check(["ILogger.debug", "ILogger.trace"], log("debug"), log("trace"));
  set("t.options.logLevel", "off");
  run("t.input", "silent");
  check("ITerminalOptions.logLevel", log("debug"), log("trace"));
  // These three methods are host callbacks. Verify the logger passed through
  // options with a live buffer value, including after a dynamic level change.
  assign("row", line(0));
  for (const level of ["info", "warn", "error"]) {
    run("t.options.logger." + level, text());
    check("ILogger." + level, log(level));
  }
  finish();
  function pointer(kind: string, column: number, row: number) {
    if (ref) {
      if (kind !== "Click") {
        statement(`mouse(t,'mouse${kind.toLowerCase()}',${column},${row})`);
      }
    } else {
      run("t.element.props.on" + (kind === "Click" ? "" : "Pointer") + kind, {
        column,
        row,
        button: 0
      });
    }
  }
  for (const oscLink of [false, true]) {
    const category = oscLink ? "ILinkHandler" : "ILink";
    const handlers = {
      activate: callback("activated", "second"),
      hover: callback("hover", "second"),
      leave: callback("leave", "second")
    };
    start(
      oscLink ? "osc-link" : "provided-link",
      oscLink ? { linkHandler: { allowNonHttpProtocols: true, ...handlers } } : {},
      true
    );
    if (!oscLink) {
      assign(
        "link",
        raw(
          expr({
            text: "docs",
            range: { start: { x: 1, y: 1 }, end: { x: 4, y: 1 } },
            decorations: { pointerCursor: true, underline: false },
            ...handlers,
            dispose: callback("linkDisposed")
          })
        )
      );
      assign(
        "provider",
        call("t.registerLinkProvider", {
          provideLinks: raw(
            c
              ? "zxv_bind(provide,link)"
              : lua
                ? "function(row,done) done(table.array(link)) end"
                : ref
                  ? "(row,done)=>done([link])"
                  : "(row:any,done:any)=>done([link])"
          )
        })
      );
    }
    write(oscLink ? "\x1b]8;;mailto:help@ziran-lang.org\x07docs\x1b]8;;\x07" : "docs");
    if (ref) {
      statement("await frame()");
    }
    pointer("Move", 1, 0);
    if (ref) {
      statement("await frame()");
    }
    check(category + ".hover", log("hover"));
    if (!oscLink) {
      check(
        [
          "ILink.range",
          "ILink.text",
          "ILink.decorations",
          "ILinkDecorations.pointerCursor",
          "ILinkDecorations.underline"
        ],
        at("link.range"),
        log("hover"),
        at("link.decorations.pointerCursor"),
        at("link.decorations.underline")
      );
    } else {
      check(
        ["ILinkHandler.allowNonHttpProtocols", "ITerminalOptions.linkHandler"],
        at("t.options.linkHandler.allowNonHttpProtocols"),
        log("hover")
      );
    }
    pointer("Down", 1, 0);
    pointer("Up", 1, 0);
    pointer("Click", 1, 0);
    check(category + ".activate", log("activated"));
    pointer("Move", 2, 1);
    check(category + ".leave", log("leave"));
    if (!oscLink) {
      check("ILink.dispose", log("linkDisposed"));
      run("provider.dispose");
    }
    finish();
  }
  // IBufferElementProvider is a structural extension point with no registration
  // method. Compare the text in a real row returned by a provider on each host.
  start("buffer-elements", {}, true);
  write("abcdefghijkl\r\nnext");
  if (ref) {
    statement("await frame()");
  }
  const rows = ref ? raw(`t.element.querySelector('.xterm-rows')`) : at("t.element");
  assign(
    "provider",
    raw(expr({ provideBufferElements: callback("provided", "seen", rows) }))
  );
  assign("element", call("provider.provideBufferElements"));
  check(
    "IBufferElementProvider.provideBufferElements",
    log("provided"),
    raw(
      ref
        ? "element.firstChild.textContent"
        : c
          ? "first_row(element)"
          : lua
            ? "element.children[1]()[1].children[1][1].children[1]"
            : "element.children[0]()[0].children[0][0].children[0]"
    )
  );
  finish();
  for (const privateMode of [true, false]) {
    start(privateMode ? "private-mode-reports" : "ansi-mode-reports");
    listen("onData", "value");
    const prefix = privateMode ? "?" : "";
    const modes = privateMode
      ? [
          1, 3, 6, 7, 8, 9, 12, 25, 45, 66, 67, 1000, 1002, 1003, 1004, 1005, 1006,
          1015, 1016, 1048, 47, 1047, 1049, 2004, 2026, 9999
        ]
      : [2, 4, 12, 20, 9999];
    for (const mode of modes) {
      const seq = "\x1b[" + prefix + mode;
      const report = () => check("VT.CSI." + prefix + "$p", mode, log("onData"));
      write(seq + "$p");
      report();
      write(seq + "h" + seq + "$p");
      report();
      write(seq + "l" + seq + "$p");
      report();
    }
    finish();
  }
  for (const scroll of [false, true]) {
    start("erase-history", { scrollOnEraseInDisplay: scroll });
    write("top\r\nsecond\r\nlast\x1b[2J");
    assign("row", line(0));
    check(
      ["ITerminalOptions.scrollOnEraseInDisplay", "VT.CSI.J"],
      active("baseY"),
      active("cursorY"),
      text()
    );
    finish();
    start("scroll-input", { scrollOnUserInput: scroll });
    write("0\r\n1\r\n2\r\n3\r\n4\r\n5\r\n6");
    run("t.scrollToTop");
    run("t.input", "key", true);
    check("ITerminalOptions.scrollOnUserInput", active("viewportY"));
    finish();
  }
  start("colors", {}, true);
  listen("onData", "value");
  for (const color of [
    "#5BE",
    "#AFFF123ABC45",
    "RGB:8/B/2",
    "rgb:12a/987/fff",
    "rgb:769f/ffff/16aa",
    "bad-value"
  ]) {
    write("\x1b]4;7;" + color + "\x07\x1b]4;7;?\x07");
    check("VT.OSC.4", log("onData"));
  }
  finish();
  start("wide-margin", { cols: 6, rows: 3 });
  write("abcd界");
  assign("row", line(0));
  check(
    ["IBuffer.cursorX", "IBufferLine.translateToString"],
    active("cursorX"),
    text()
  );
  write("x");
  assign("next", line(1));
  check(
    "IBufferLine.isWrapped",
    at("next.isWrapped"),
    call("next.translateToString", true)
  );
  finish();
  start("parser-chain");
  run("t.parser.registerCsiHandler", { final: "C" }, callback("first", "value", false));
  assign(
    "sub",
    call("t.parser.registerCsiHandler", { final: "C" }, callback("last", "value", true))
  );
  write("\x1b[3C");
  check(
    "IParser.registerCsiHandler",
    exists(log("first")),
    log("last"),
    active("cursorX")
  );
  run("sub.dispose");
  write("\x1b[4C");
  check("IParser.registerCsiHandler", log("first"), active("cursorX"));
  finish();
  start("title-stack", { windowOptions: { pushTitle: true, popTitle: true } });
  listen("onTitleChange", "value");
  write("\x1b]2;before\x07\x1b[22;2t\x1b]2;after\x07\x1b[23;2t");
  check(["IWindowOptions.pushTitle", "IWindowOptions.popTitle"], log("onTitleChange"));
  finish();
  const sequences: Record<string, string> = {
    "@": "\x1b[2@",
    " @": "\x1b[2 @",
    " A": "\x1b[1 A",
    A: "\x1b[A",
    B: "\x1b[B",
    C: "\x1b[3C",
    D: "\x1b[2D",
    E: "\x1b[E",
    F: "\x1b[F",
    G: "\x1b[7G",
    H: "\x1b[4;2H",
    I: "\x1b[I",
    J: "\x1b[J",
    "?J": "\x1b[?J",
    K: "\x1b[1K",
    "?K": "\x1b[?K",
    L: "\x1b[L",
    M: "\x1b[M",
    P: "\x1b[2P",
    S: "\x1b[S",
    T: "\x1b[T",
    X: "\x1b[2X",
    Z: "\x1b[Z",
    "`": "\x1b[7`",
    a: "\x1b[2a",
    b: "Z\x1b[3b",
    c: "\x1b[c",
    ">c": "\x1b[>c",
    d: "\x1b[3d",
    e: "\x1b[2e",
    f: "\x1b[3;6f",
    g: "\x1b[3g\t",
    h: "\x1b[4h",
    "?h": "\x1b[?1h",
    l: "\x1b[4h\x1b[4l",
    "?l": "\x1b[?7l",
    m: "\x1b[1;31m",
    n: "\x1b[6n",
    "?n": "\x1b[?6n",
    "!p": "\x1b[4h\x1b[!p",
    " q": "\x1b[3 q\x1bP$q q\x1b\\",
    r: "\x1b[2;3r\x1b[3;1H\n",
    s: "\x1b[s\x1b[H\x1b[u",
    u: "\x1b[s\x1b[4;1H\x1b[u",
    t: "\x1b[18t",
    "'}": "\x1b[2'}",
    "'~": "\x1b[2'~",
    '"q': '\x1b[1"qQ\x1b[0"q\x1b[?2K',
    $p: "\x1b[4$p",
    "?$p": "\x1b[?7$p"
  };
  const controls: Record<string, string> = {
    BEL: "\x07",
    LF: "\n",
    VT: "\v",
    FF: "\f",
    CR: "\r",
    BS: "\b",
    HT: "\t",
    SO: "\x1b)0\x0eq",
    SI: "\x1b)0\x0eq\x0fq",
    IND: "\x84",
    NEL: "\x85",
    HTS: "\x88\r\t"
  };
  const escapes: Record<string, string> = {
    "7": "\x1b7\x1b[H\x1b8",
    "8": "\x1b7\x1b[3;3H\x1b8",
    H: "\x1bH\r\t",
    ">": "\x1b=\x1b>",
    n: "\x1b*0\x1bnq",
    o: "\x1b+0\x1boq",
    "|": "\x1b+0\x1b|q",
    "}": "\x1b*0\x1b}q",
    "~": "\x1b)0\x1b~q",
    "%@": "\x1b(0\x1b%@q",
    "%G": "\x1b(0\x1b%Gq"
  };
  const osc = (n: number, text: string) => `\x1b]${n};${text}\x07`;
  for (const selector of group("VT")) {
    const kind = selector.split(".")[0],
      id = selector.slice(kind.length + 1),
      feature = "VT." + selector;
    const color = kind === "OSC" && ![0, 1, 2, 8].includes(+id);
    start(
      "sequence-" + selector,
      { windowOptions: { getWinSizeChars: true, pushTitle: true, popTitle: true } },
      color
    );
    listen("onData", "value");
    listen("onBell");
    listen("onTitleChange", "value");
    write("ABCDE\r\n123456\r\nxyz\x1b[2;4H");
    let data =
      kind === "CSI"
        ? sequences[id]
        : kind === "ESC"
          ? (escapes[id] ?? "\x1b" + id)
          : kind === "DCS"
            ? "\x1bP$qm\x1b\\"
            : controls[id];
    if (kind === "ESC" && id.length === 2 && "()*+-./".includes(id[0])) {
      const shift: Record<string, string> = {
        "(": "",
        ")": "\x0e",
        "*": "\x1bn",
        "+": "\x1bo",
        "-": "\x0e",
        ".": "\x1bn",
        "/": "\x1bo"
      };
      data = "\x1b" + id + shift[id[0]] + "#@[\\]^_`{|}~qyz";
    }
    if (kind === "OSC") {
      const n = +id,
        base = n % 100,
        prefix = base === 4 ? "3;" : "";
      data = osc(n, "new title");
      if (n === 8) {
        data = osc(8, ";https://ziran-lang.org") + "H" + osc(8, ";");
      }
      if (color) {
        data =
          osc(base, prefix + "#335577") +
          (n >= 100 ? osc(n, base === 4 ? "3" : "") : "") +
          osc(base, prefix + "?");
      }
    }
    if (!data) {
      throw Error("Missing sequence " + selector);
    }
    write(data + "!");
    const values = [
      active("cursorX"),
      active("cursorY"),
      at("t.modes.insertMode"),
      at("t.modes.applicationCursorKeysMode"),
      at("t.modes.applicationKeypadMode"),
      at("t.modes.wraparoundMode"),
      log("onBell"),
      log("onTitleChange"),
      log("onData")
    ];
    for (let i = 0; i < 4; i++) {
      assign("r" + i, line(i));
      values.push(call("r" + i + ".translateToString", true));
    }
    if (selector === "CSI.m" || selector === "OSC.8") {
      assign("styled", call("r1.getCell", 3));
      values.push(
        call("styled.isUnderline"),
        call("styled.getFgColor"),
        call("styled.isAttributeDefault")
      );
    }
    check(feature, ...values);
    finish();
  }
  return out;
}
