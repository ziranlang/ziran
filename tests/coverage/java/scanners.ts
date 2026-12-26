import type { Case } from "./cases.ts";
export const scanners: Case[] = [];
const scan = "java.util.Scanner",
  pat = "java.util.regex.Pattern",
  str = "java.lang.String";
function probe(sig: string, source: string, expression: string, before = "") {
  const api = scan + "." + sig;
  scanners.push({
    api,
    id: "scanners-" + api,
    section: "",
    batch: true,
    setup: `var a=new ${scan}(${source});` + before,
    expression
  });
}
probe(`Scanner(${str})`, '" 42  8"', "a.nextInt()+a.nextInt()");
probe(
  "Scanner(java.lang.Readable)",
  'new java.io.StringReader("green 78")',
  'a.next()+"/"+a.nextInt()'
);
for (const [type, arg] of [
  ["", ""],
  [str, ',"UTF-8"'],
  ["java.nio.charset.Charset", ",java.nio.charset.StandardCharsets.UTF_8"]
])
  probe(
    `Scanner(java.io.InputStream${type ? "," + type : ""})`,
    `new java.io.ByteArrayInputStream(new byte[]{65,32,52,50})${arg}`,
    'a.next()+"/"+a.nextInt()'
  );
const text = '"alpha   123\\r\\nbeta 77"';
probe("hasNext()", text, 'a.hasNext()+"/"+a.next()');
probe("next()", text, 'a.next()+"/"+a.next()');
probe("nextLine()", text, 'a.nextLine()+"/"+a.nextLine()', "a.next();");
probe("hasNextLine()", text, "a.hasNextLine()", "a.nextLine();a.nextLine();");
probe("ioException()", text, "a.ioException()==null", "a.nextLine();");
probe("match()", text, 'a.match().group()+"/"+a.match().start()', "a.next();a.next();");
probe("delimiter()", text, "a.delimiter().pattern()", 'a.useDelimiter("[0-9]+");');
probe(
  "reset()",
  text,
  'a.reset().radix()+"/"+a.next()',
  'a.useRadix(8);a.useDelimiter("x");'
);
probe("radix()", text, "a.radix()", "a.useRadix(7);");
probe("useRadix(int)", '"ff 10"', "a.useRadix(16).nextInt()+a.nextInt()");
probe(
  "locale()",
  text,
  "a.locale().getLanguage()",
  "a.useLocale(java.util.Locale.GERMANY);"
);
probe(
  "useLocale(java.util.Locale)",
  '"1.234,5"',
  "a.useLocale(java.util.Locale.GERMANY).nextDouble()"
);
for (const type of [str, pat]) {
  const p = (s: string) => (type === str ? `"${s}"` : `${pat}.compile("${s}")`);
  probe(
    `useDelimiter(${type})`,
    '"one::two:three"',
    `a.useDelimiter(${p(":+")}).next()+"/"+a.next()`
  );
  probe(`hasNext(${type})`, text, `a.hasNext(${p("[a-z]+")})+"/"+a.next()`);
  probe(`next(${type})`, text, `a.next(${p("[a-z]+")})`);
  probe(`skip(${type})`, text, `a.skip(${p("[a-z]+")}).nextInt()`);
  probe(`findInLine(${type})`, text, `a.findInLine(${p("[0-9]+")})`);
  probe(
    `findWithinHorizon(${type},int)`,
    text,
    `a.findWithinHorizon(${p("beta")},8)+"/"+a.findWithinHorizon(${p("beta")},30)`
  );
}
for (const name of ["Byte", "Short", "Int", "Long"])
  for (const radix of [false, true]) {
    const type = radix ? "int" : "",
      arg = radix ? "16" : "";
    const source = radix ? '"-7f 1a"' : '"-127 +42"';
    probe(
      `next${name}(${type})`,
      source,
      `a.next${name}(${arg})+"/"+a.next${name}(${arg})`
    );
    probe(`hasNext${name}(${type})`, source, `a.hasNext${name}(${arg})+"/"+a.next()`);
  }
for (const [name, value] of [
  ["Boolean", "TrUe"],
  ["Float", "1.25"],
  ["Double", "-9.125"]
]) {
  probe(`hasNext${name}()`, `"${value} text"`, `a.hasNext${name}()+"/"+a.next()`);
  probe(`next${name}()`, `"${value} text"`, `a.next${name}()+"/"+a.hasNext${name}()`);
}
probe("tokens()", text, "a.tokens().count()");
for (const type of [str, pat])
  probe(
    `findAll(${type})`,
    text,
    `a.findAll(${type === str ? '"[0-9]+"' : pat + '.compile("[0-9]+")'}).count()`
  );
