import type { Case } from "./cases.ts";
export const logging: Case[] = [];
const pkg = "java.util.logging.";
const level = pkg + "Level";
const logger = pkg + "Logger";
const record = pkg + "LogRecord";
const manager = pkg + "LogManager";
const handler = pkg + "Handler";
const filter = pkg + "Filter";
const str = "java.lang.String";
const obj = "java.lang.Object";
const thrown = "java.lang.Throwable";
const supplier = "java.util.function.Supplier";
function group(name: string, init: string) {
  return (sig: string, expr: string, before = "") => {
    const api = pkg + name + "." + sig;
    logging.push({
      api,
      id: "logging-" + api,
      section: "",
      batch: true,
      setup: init + before,
      expression: expr
    });
  };
}
const lv = group("Level", "");
lv(`parse(${str})`, `${level}.parse("800")==${level}.INFO`);
lv(`equals(${obj})`, `${level}.parse("795").equals(${level}.parse("795"))`);
lv("getLocalizedName()", `${level}.WARNING.getLocalizedName()`);
lv("getResourceBundleName()", `${level}.INFO.getResourceBundleName()`);
const rec = `var r=new ${record}(${level}.WARNING,"one");`;
const r = group("LogRecord", rec);
r(`LogRecord(${level},${str})`, 'r.getMessage()+"/"+r.getLevel().intValue()');
for (const [key, type, arg, read] of [
  ["SourceClassName", str, '"Night"', ""],
  ["SourceMethodName", str, '"start"', ""],
  ["LoggerName", str, '"org.sleep"', ""],
  ["Message", str, '"changed"', ""],
  ["ResourceBundleName", str, '"example"', ""],
  ["Level", level, level + ".FINE", ".intValue()"],
  ["ThreadID", "int", "123", ""],
  ["LongThreadID", "long", "32767", ""],
  ["SequenceNumber", "long", "808", ""],
  ["Millis", "long", "123456", ""],
  ["Parameters", obj + "[]", 'new String[]{"a","b"}', "[1]"],
  ["Thrown", thrown, 'new RuntimeException("error")', "!=null"]
])
  for (const sig of [`get${key}()`, `set${key}(${type})`])
    r(sig, `r.get${key}()${read}`, `r.set${key}(${arg});`);
r("getResourceBundle()", "r.getResourceBundle()==null");
const log = `var a=${logger}.getAnonymousLogger();a.setUseParentHandlers(false);a.setLevel(${level}.ALL);`;
const g = group("Logger", log);
g("getAnonymousLogger()", "a.getName()==null");
g(`getAnonymousLogger(${str})`, `${logger}.getAnonymousLogger(null).getName()==null`);
g("getGlobal()", `${logger}.getGlobal().getName()`);
g(`getLogger(${str})`, `${logger}.getLogger("night")==${logger}.getLogger("night")`);
g(`getLogger(${str},${str})`, `${logger}.getLogger("day",null).getName()`);
g("getName()", `${logger}.getLogger("day.time").getName()`);
g(
  "getParent()",
  `${logger}.getLogger("night.clock").getParent()==parent`,
  `var parent=${logger}.getLogger("night");`
);
g(
  `setParent(${logger})`,
  "a.getParent()==other",
  `var other=${logger}.getAnonymousLogger();a.setParent(other);`
);
g("getResourceBundleName()", "a.getResourceBundleName()==null");
g("getResourceBundle()", "a.getResourceBundle()==null");
for (const sig of ["getUseParentHandlers()", "setUseParentHandlers(boolean)"])
  g(sig, "a.getUseParentHandlers()");
for (const sig of ["getLevel()", `setLevel(${level})`, `isLoggable(${level})`])
  g(
    sig,
    `a.getLevel().intValue()+"/"+a.isLoggable(${level}.FINE)+"/"+a.isLoggable(${level}.SEVERE)`,
    `a.setLevel(${level}.INFO);`
  );
const capture = `String[] seen={"none"};${filter} f=e->{seen[0]=e.getLevel().getName()+"/"+e.getMessage();return false;};a.setFilter(f);`;
for (const sig of ["getFilter()", `setFilter(${filter})`])
  g(sig, "a.getFilter()==f", capture);
const logTest = group("Logger", log + capture);
const lazy = `${supplier}<String> message=()->"lazy";`;
for (const method of ["finest", "finer", "fine", "config", "info", "warning", "severe"])
  for (const [type, arg] of [
    [str, '"active"'],
    [supplier, "message"]
  ])
    logTest(`${method}(${type})`, "seen[0]", lazy + `a.${method}(${arg});`);
for (const name of ["log", "logp"])
  for (const [type, arg] of [
    [str, '"entry"'],
    [supplier, "message"],
    [str + "," + obj, '"one {0}","value"'],
    [str + "," + obj + "[]", '"two {0}",new String[]{"x"}'],
    [str + "," + thrown, '"fail",new RuntimeException("no")'],
    [thrown + "," + supplier, 'new RuntimeException("no"),message']
  ]) {
    const p = name === "logp";
    logTest(
      `${name}(${level},${p ? str + "," + str + "," : ""}${type})`,
      "seen[0]",
      lazy + `a.${name}(${level}.WARNING,${p ? '"Class","method",' : ""}${arg});`
    );
  }
logTest(`log(${record})`, "seen[0]", rec + "a.log(r);");
for (const name of ["entering", "exiting", "throwing"])
  for (const [type, arg] of name === "throwing"
    ? [[thrown, 'new RuntimeException("fail")']]
    : [
        ["", ""],
        [obj, '"arg"'],
        ...(name === "entering" ? [[obj + "[]", 'new String[]{"a","b"}']] : [])
      ])
    logTest(
      `${name}(${str},${str}${type ? "," + type : ""})`,
      "seen[0]",
      `a.${name}("A","b"${arg ? "," + arg : ""});`
    );
const fmt = `var formatter=new ${pkg}SimpleFormatter();`;
const fmtTest = group(
  "Formatter",
  `${pkg}Formatter formatter=new ${pkg}SimpleFormatter();` + rec
);
fmtTest(
  `formatMessage(${record})`,
  "formatter.formatMessage(r)",
  'r.setMessage("{1}: {0}");r.setParameters(new String[]{"a","b"});'
);
for (const name of ["getHead", "getTail"])
  fmtTest(`${name}(${handler})`, `formatter.${name}(null).length()`);
group("SimpleFormatter", fmt)("SimpleFormatter()", "formatter.formatMessage(r)", rec);
const target = `var out=new java.io.ByteArrayOutputStream();${fmt}var h=new ${pkg}StreamHandler(out,formatter);`;
const hand = group("Handler", target + rec + `${handler} a=h;`);
for (const [name, type, arg, read] of [
  ["Level", level, level + ".SEVERE", "a.getLevel().intValue()"],
  ["Formatter", pkg + "Formatter", "formatter", "a.getFormatter()==formatter"],
  ["Filter", filter, "f", "a.getFilter()==f"],
  ["ErrorManager", pkg + "ErrorManager", "errors", "a.getErrorManager()==errors"]
])
  for (const sig of [`get${name}()`, `set${name}(${type})`])
    hand(
      sig,
      read,
      `${filter} f=e->false;var errors=new ${pkg}ErrorManager();a.set${name}(${arg});`
    );
hand(`isLoggable(${record})`, "a.isLoggable(r)", `a.setLevel(${level}.SEVERE);`);
hand("getEncoding()", "a.getEncoding()==null");
for (const sig of [
  `addHandler(${handler})`,
  `removeHandler(${handler})`,
  "getHandlers()"
])
  g(
    sig,
    "a.getHandlers().length",
    target +
      "a.addHandler(h);" +
      (sig.startsWith("remove") ? "a.removeHandler(h);" : "")
  );
const stream = group("StreamHandler", target + rec);
stream("StreamHandler()", "!a.isLoggable(r)", `var a=new ${pkg}StreamHandler();`);
stream(
  `StreamHandler(java.io.OutputStream,${pkg}Formatter)`,
  "h.getFormatter()==formatter"
);
stream(`isLoggable(${record})`, "h.isLoggable(r)");
const memory = `var m=new ${pkg}MemoryHandler(h,2,${level}.SEVERE);`;
const sink = `int[] n={0};${filter} f=e->{n[0]+=e.getLevel().intValue();return false;};h.setFilter(f);`;
const mem = group("MemoryHandler", target + rec + memory + sink);
mem(`MemoryHandler(${handler},int,${level})`, "m.getPushLevel().getName()");
mem("getPushLevel()", "m.getPushLevel().intValue()");
mem(`setPushLevel(${level})`, "n[0]", `m.setPushLevel(${level}.INFO);m.publish(r);`);
mem(
  `publish(${record})`,
  "n[0]",
  `m.publish(r);m.publish(r);m.publish(new ${record}(${level}.SEVERE,"go"));`
);
mem("push()", "n[0]", "m.publish(r);m.publish(r);m.push();m.push();");
mem(`isLoggable(${record})`, "m.isLoggable(r)");
mem("close()", "m.isLoggable(r)", "m.close();");
const mg = group(
  "LogManager",
  `var mgr=${manager}.getLogManager();var sample=${logger}.getLogger("example.night");`
);
mg("getLogManager()", `mgr==${manager}.getLogManager()`);
mg(
  `getLogger(${str})`,
  'mgr.getLogger("example.night")==sample&&mgr.getLogger("no.such.name")==null'
);
for (const type of ["Handler", "StreamHandler"]) {
  const h = group(type, target + rec + `${pkg + type} a=h;`);
  for (const sig of [`publish(${record})`, "flush()", "close()"])
    h(
      sig,
      'out.toString().contains("WARNING: one")',
      "a.publish(r);" + (sig === "close()" ? "a.close();" : "a.flush();")
    );
  for (const sig of ["setEncoding(java.lang.String)"])
    h(
      sig,
      "a.getEncoding()",
      `try{a.setEncoding("UTF-8");}catch(Exception ex){throw new RuntimeException("encoding");}`
    );
}
mem(
  "flush()",
  'out.toString().contains("WARNING: one")',
  "h.setFilter(null);m.publish(r);m.push();m.flush();"
);
group("Filter", rec + `${filter} f=e->e.getLevel().intValue()>500;`)(
  `isLoggable(${record})`,
  "f.isLoggable(r)"
);
group("ErrorManager", target)(
  `ErrorManager()`,
  "h.getErrorManager()==e",
  `var e=new ${pkg}ErrorManager();h.setErrorManager(e);`
);
