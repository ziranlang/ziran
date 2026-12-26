import type { Case } from "./cases.ts";

export const streamValues: Case[] = [];

function group(owner: string, base: string) {
  return (sig: string, expression: string, steps = "") => {
    const api = owner + "." + sig;
    streamValues.push({
      id: "streamValues-" + api,
      api,
      section: "",
      batch: true,
      setup: `String result;try{${base}${steps}result=""+(${expression});}catch(Exception ex){throw new RuntimeException();}`,
      expression: "result"
    });
  };
}

const io = "java.io.",
  source = io + "InputStream",
  sink = io + "OutputStream",
  out = "var out=new java.io.ByteArrayOutputStream();",
  S = "java.lang.String";
for (const chars of [true, false]) {
  const input = chars ? "PipedReader" : "PipedInputStream",
    output = chars ? "PipedWriter" : "PipedOutputStream",
    r = io + input,
    w = io + output,
    kind = chars ? "char" : "byte";
  const data = `var a=new ${kind}[]{65,66,67};`,
    start = `var w=new ${w}();`,
    connect = `var r=new ${r}(w,4);`,
    both = data + start + connect;
  const read = group(r, both),
    write = group(w, both);
  const r0 = group(r, start),
    w0 = group(w, `var r=new ${r}();`);
  for (const size of ["", "int"]) {
    r0(
      `${input}(${size})`,
      "r.read()",
      `var r=new ${r}(${size ? "5" : ""});r.connect(w);w.write(65);`
    );
    r0(
      `${input}(${w}${size ? ",int" : ""})`,
      "r.read()",
      `var r=new ${r}(w${size ? ",5" : ""});w.write(66);`
    );
  }
  w0(`${output}()`, "r.read()", start + "w.connect(r);w.write(67);");
  w0(`${output}(${r})`, "r.read()", `var w=new ${w}(r);w.write(68);`);
  r0(`connect(${w})`, "r.read()", `var r=new ${r}();r.connect(w);w.write(70);`);
  w0(`connect(${r})`, "r.read()", start + "w.connect(r);w.write(71);");
  read(
    chars ? "ready()" : "available()",
    chars ? "r.ready()" : "r.available()",
    "w.write(a);r.read();"
  );
  read("read()", 'r.read()+":"+r.read()', "w.write(8364);w.close();");
  read(
    `read(${kind}[],int,int)`,
    'r.read(a,1,2)+":"+(a[1]+0)+":"+(a[2]+0)',
    "w.write(72);w.write(73);w.close();"
  );
  read(
    "close()",
    "failed",
    "r.close();boolean failed=false;try{w.write(65);}catch(Exception ignored){failed=true;}"
  );
  write("close()", 'r.read()+":"+r.read()', "w.write(71);w.close();");
  write("flush()", "r.read()", "w.write(75);w.flush();");
  write("write(int)", "r.read()", "w.write(511);");
  write(
    `write(${kind}[],int,int)`,
    'r.read()+":"+r.read()+":"+r.read()',
    "w.write(a);r.read();r.read();w.write(a,1,2);"
  );
}
const line = group(
  io + "LineNumberInputStream",
  "var a=new byte[]{65,13,10,66,13,67,10};var r=new java.io.LineNumberInputStream(new java.io.ByteArrayInputStream(a));"
);
line(`LineNumberInputStream(${source})`, "r.getLineNumber()");
line("available()", "r.available()", "r.read();r.read();");
line("getLineNumber()", "r.getLineNumber()", "r.readAllBytes();");
line("setLineNumber(int)", "r.getLineNumber()", "r.setLineNumber(10);r.skip(2);");
line("read()", 'r.read()+":"+r.read()', "r.read();");
line(
  "read(byte[],int,int)",
  'r.read(b,1,5)+":"+b[3]+":"+r.getLineNumber()',
  "var b=new byte[8];"
);
line("skip(long)", 'r.skip(4)+":"+r.read()');
line(
  "mark(int)",
  'r.read()+":"+r.getLineNumber()',
  "r.skip(4);r.mark(5);r.read();r.reset();"
);
line(
  "reset()",
  'r.getLineNumber()+":"+r.read()',
  "r.mark(10);r.readAllBytes();r.reset();"
);
const str = group(
  io + "StringBufferInputStream",
  'var r=new java.io.StringBufferInputStream("Aé€B");'
);
str(`StringBufferInputStream(${S})`, "r.available()");
str("available()", "r.available()", "r.read();");
str("read()", 'r.read()+":"+r.read()', "r.read();");
str("read(byte[],int,int)", 'r.read(b,0,3)+":"+b[2]', "var b=new byte[3];");
str("reset()", "r.read()", "r.skip(3);r.reset();");
str("skip(long)", "r.skip(20)");
for (const kind of ["Float", "Double"]) {
  for (const suffix of ["", "Stream"]) {
    const w = io + "DataOutput" + suffix,
      r = io + "DataInput" + suffix;
    const setup =
      out +
      `${w} w=new java.io.DataOutputStream(out);w.write${kind}(${kind === "Float" ? "-23.625f" : "-23.625"});${r} r=new java.io.DataInputStream(new java.io.ByteArrayInputStream(out.toByteArray()));`;
    group(w, setup)(
      `write${kind}(${kind.toLowerCase()})`,
      'out.size()+":"+out.toByteArray()[0]'
    );
    group(r, setup)(`read${kind}()`, `r.read${kind}()==-23.625`);
  }
}
const cause = 'var cause=new IllegalArgumentException("invalid input");',
  exc = "java.lang.Exception",
  thr = "java.lang.Throwable",
  tr = "javax.xml.transform.",
  st = "javax.xml.stream.";
for (const owner of [
  "javax.xml.parsers.FactoryConfigurationError",
  st + "FactoryConfigurationError",
  tr + "TransformerFactoryConfigurationError"
]) {
  const cls = owner.slice(owner.lastIndexOf(".") + 1),
    add = group(owner, cause),
    make = `new ${owner}`;
  add(cls + "()", make + "().getMessage()==null");
  add(`${cls}(${S})`, make + '("factory").toString()');
  add(`${cls}(${exc})`, make + "(cause).getMessage()");
  add(`${cls}(${exc},${S})`, make + '(cause,"configuration").getMessage()');
  if (owner.startsWith(st)) {
    add(`${cls}(${S},${exc})`, make + '("failed",cause).getCause()==cause');
  }
  add("getException()", make + "(cause).getException()==cause");
  add("getCause()", make + '(cause,"invalid").getCause()==cause');
  add("getMessage()", make + '(cause,"message").getMessage()');
}
const loc = tr + "SourceLocator";
for (const cls of ["TransformerException", "TransformerConfigurationException"]) {
  const owner = tr + cls,
    make = `new ${owner}`,
    add = group(owner, cause + `${loc} loc=null;`);
  add(`${cls}(${S})`, make + '("invalid").toString()');
  add(`${cls}(${thr})`, make + "(cause).getMessage()");
  add(`${cls}(${S},${thr})`, make + '("",cause).getMessage()');
  add(`${cls}(${S},${loc})`, make + '("missing",loc).getMessageAndLocation()');
  add(`${cls}(${S},${loc},${thr})`, make + '("xml",loc,cause).getCause()==cause');
  if (cls === "TransformerConfigurationException") {
    add(cls + "()", make + "().getMessage()");
    continue;
  }
  add("getCause()", make + "(cause).getCause()==cause");
  add("getException()", make + "(cause).getException()==cause");
  add(
    "initCause(" + thr + ")",
    "x.initCause(cause)==x&&x.getCause()==cause",
    `var x=${make}("one");`
  );
  add("getLocator()", make + '("one").getLocator()==null');
  add(
    `setLocator(${loc})`,
    "x.getLocator()==null",
    `var x=${make}("one");x.setLocator(loc);`
  );
  add("getLocationAsString()", make + '("err").getLocationAsString()==null');
  add("getMessageAndLocation()", make + '("message",cause).getMessageAndLocation()');
}
const inputFactory = st + "XMLInputFactory.newFactory()",
  outputFactory = st + "XMLOutputFactory.newFactory()",
  reader = 'new java.io.StringReader("<book/>")';
const xmlError = st + "XMLStreamException",
  makeStream = `new ${xmlError}`,
  location = st + "Location",
  err = group(
    xmlError,
    cause +
      `var reader=${inputFactory}.createXMLStreamReader(${reader});var here=reader.getLocation();`
  );
err(
  `XMLStreamException(${S},${thr})`,
  makeStream + '("error",cause).getCause()==cause'
);
err(`XMLStreamException(${thr})`, makeStream + "(cause).getMessage()");
err(
  `XMLStreamException(${S},${location})`,
  makeStream + '("problem",here).getMessage().replace("\\n","|")'
);
err(
  `XMLStreamException(${S},${location},${thr})`,
  makeStream + '("problem",here,cause).getNestedException()==cause'
);
err("getLocation()", makeStream + '("problem",here).getLocation()==here');
err("getNestedException()", makeStream + "(cause).getNestedException()==cause");
for (const isSource of [true, false]) {
  const type = isSource ? "Source" : "Result",
    cls = "StAX" + type,
    owner = tr + "stax." + cls,
    role = isSource ? "Reader" : "Writer";
  for (const event of [true, false]) {
    const iface = "XML" + (event ? "Event" : "Stream") + role;
    const init = isSource
      ? `${inputFactory}.create${iface}("urn:book",${reader})`
      : `${outputFactory}.create${iface}(new java.io.StringWriter())`;
    const add = group(owner, `var value=${init};var x=new ${owner}(value);`);
    add(`${cls}(${st}${iface})`, `x.get${iface}()==value`);
    add(
      `get${iface}()`,
      `x.get${iface}()==value&&x.getXML${event ? "Stream" : "Event"}${role}()==null`
    );
    if (!event) {
      add("getSystemId()", "x.getSystemId()");
      if (isSource) {
        add("isEmpty()", "x.isEmpty()");
      }
      add(
        `setSystemId(${S})`,
        "failed",
        'boolean failed=false;try{x.setSystemId("urn:other");}catch(Exception ignored){failed=true;}'
      );
    }
  }
  const val = group(
    tr + type,
    `${tr}${type} v=new ${tr}stream.Stream${type}("urn:one");`
  );
  val("getSystemId()", "v.getSystemId()");
  val(`setSystemId(${S})`, "v.getSystemId()", 'v.setSystemId("urn:two");');
  if (isSource) {
    val("isEmpty()", "v.isEmpty()");
  }
}
