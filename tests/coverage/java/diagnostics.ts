import type { Case } from "./cases.ts";

export const diagnostics: Case[] = [];
const str = "java.lang.String";

function check(owner: string, member: string, setup: string, expression: string) {
  const api = owner + "." + member;
  diagnostics.push({
    id: "diagnostic-" + api,
    ...(member.includes("(") ? { api } : { field: api }),
    section: "",
    batch: true,
    setup,
    expression
  });
}

function construct(
  owner: string,
  types: string,
  args: string,
  observe: string,
  prepare = ""
) {
  const name = owner.split(".").at(-1);
  check(
    owner,
    `${name}(${types})`,
    prepare + `var e=new ${owner}(${args});String text=e.toString();`,
    `text.replace('\\n','|')+"/"+(${observe})`
  );
}

function compare(owner: string, methods: string[], a: string, b: string) {
  for (const method of methods) {
    check(
      owner,
      method + "()",
      `var a=new ${owner}(${a});var b=new ${owner}(${b});`,
      `a.${method}()+"/"+b.${method}()`
    );
  }
}

const script = "javax.script.ScriptException";
const location = '"parse","main.js",42,7';
construct(script, str, '"failure"', "e.getFileName()==null");
construct(
  script,
  "java.lang.Exception",
  "cause",
  "e.getCause()==cause",
  'var cause=new Exception("source");'
);
construct(script, `${str},${str},int`, '"parse","main.js",42', "e.getColumnNumber()");
construct(
  script,
  `${str},${str},int,int`,
  location,
  'e.getLineNumber()+"/"+e.getColumnNumber()'
);
compare(
  script,
  ["getLineNumber", "getColumnNumber", "getFileName"],
  location,
  '"unknown"'
);
check(
  script,
  "getMessage()",
  `var a=new ${script}(${location});var b=new ${script}("x",null,1,3);var c=new ${script}("y","lib",-1,0);`,
  'a.getMessage()+"/"+b.getMessage()+"/"+c.getMessage()'
);
const regex = "java.util.regex.PatternSyntaxException";
const bad = '"bad group","a\\tb(",3',
  unknown = '"unknown","abc",-1';
construct(regex, `${str},${str},int`, bad, "e.getIndex()");
compare(regex, ["getDescription", "getPattern", "getIndex"], bad, unknown);
check(
  regex,
  "getMessage()",
  `var a=new ${regex}(${bad});var b=new ${regex}(${unknown});var c=new ${regex}("end","abc",3);String s=a.getMessage()+"/"+b.getMessage()+"/"+c.getMessage();`,
  `s.replace('\\n','|')`
);
const badLocation = "javax.swing.text.BadLocationException",
  changed = "javax.swing.text.ChangedCharSetException";
construct(badLocation, str + ",int", '"range",7', "e.offsetRequested()");
compare(badLocation, ["offsetRequested"], '"range",7', '"before",-1');
construct(
  changed,
  str + ",boolean",
  '"UTF-8",true',
  'e.getCharSetSpec()+"/"+e.keyEqualsCharSet()'
);
compare(
  changed,
  ["getCharSetSpec", "keyEqualsCharSet"],
  '"UTF-8",true',
  '"text/html; charset=ASCII",false'
);
for (const name of [
  "DOMException",
  "events.EventException",
  "ls.LSException",
  "ranges.RangeException",
  "xpath.XPathException"
]) {
  const owner = "org.w3c.dom." + name;
  construct(owner, "short," + str, '(short)7,"invalid"', "e.code");
  check(
    owner,
    "code",
    `var e=new ${owner}((short)8,"original");short initial=e.code;e.code=(short)-3;String result="";try{throw e;}catch(${owner} caught){result=initial+"/"+caught.code+"/"+caught.getMessage();}`,
    "result"
  );
}
const printer = "java.awt.print.PrinterIOException",
  io = 'var cause=new java.io.IOException("offline");';
construct(printer, "java.io.IOException", "cause", "e.getCause()==cause", io);
for (const method of ["getCause", "getIOException"]) {
  check(
    printer,
    method + "()",
    io + `var e=new ${printer}(cause);`,
    `e.${method}()==cause`
  );
}
const agent = "com.sun.tools.attach.AgentInitializationException",
  internal = "com.sun.jdi.InternalException",
  unloaded = "com.sun.jdi.ClassNotLoadedException";
for (const [owner, method] of [
  [agent, "returnValue"],
  [internal, "errorCode"]
]) {
  construct(owner, "", "", `e.${method}()`);
  construct(owner, str, '"detail"', `e.${method}()`);
  construct(owner, str + ",int", '"detail",34', `e.${method}()`);
  compare(owner, [method], '"code",-7', '"missing"');
}
construct(internal, "int", "27", "e.errorCode()");
construct(unloaded, str, '"p.Type"', "e.className()");
construct(unloaded, str + "," + str, '"p.Type","deferred"', "e.className()");
compare(unloaded, ["className"], '"p.A"', '"p.B","deferred"');
