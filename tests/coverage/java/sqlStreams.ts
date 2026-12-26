import type { Case } from "./cases.ts";
export const sqlStreams: Case[] = [];
const serial = "javax.sql.rowset.serial.",
  input = serial + "SQLInputImpl",
  output = serial + "SQLOutputImpl",
  apiIn = "java.sql.SQLInput",
  apiOut = "java.sql.SQLOutput";
function check(owner: string, sig: string, code: string, read: string) {
  const api = owner + "." + sig;
  sqlStreams.push({
    api,
    id: "sqlStreams-" + api,
    section: "",
    batch: true,
    setup: `String r="";try{${code}r=""+(${read});}catch(Exception ex){throw new RuntimeException("SQL stream failed");}`,
    expression: "r"
  });
}
const source = (owner: string, args: string) =>
  `${owner} a=new ${input}(new Object[]{${args}},java.util.Map.of());`;
const sink = (owner: string) =>
  `var v=new java.util.Vector<Object>();${owner} a=new ${output}(v,java.util.Map.of());`;
check(
  input,
  "SQLInputImpl(java.lang.Object[],java.util.Map)",
  source(input, '"one","two"'),
  "a.readString()+a.readString()"
);
check(
  output,
  "SQLOutputImpl(java.util.Vector,java.util.Map)",
  sink(output) + 'a.writeString("one");a.writeString("two");',
  "v.get(1)"
);
const values = [
  ["Boolean", "boolean", "true", ""],
  ["Byte", "byte", "(byte)37", ""],
  ["Short", "short", "(short)1234", ""],
  ["Int", "int", "4567", ""],
  ["Long", "long", "1700000000123L", ""],
  ["Float", "float", "1.25f", ""],
  ["Double", "double", "-123.75", ""],
  ["String", "java.lang.String", '"alpha"', ""],
  ["NString", "java.lang.String", '"青"', ""],
  ["Bytes", "byte[]", "new byte[]{4,8,15}", "[1]"],
  ["Blob", "java.sql.Blob", `new ${serial}SerialBlob(new byte[]{4,8,15})`, ".length()"],
  [
    "Clob",
    "java.sql.Clob",
    `new ${serial}SerialClob(new char[]{\'x\',\'y\'})`,
    ".length()"
  ],
  [
    "BigDecimal",
    "java.math.BigDecimal",
    'new java.math.BigDecimal("12.375")',
    ".toString()"
  ]
];
for (const [name, type, value, read] of values) {
  for (const o of [input, apiIn])
    check(o, `read${name}()`, source(o, value), `a.read${name}()${read}`);
  if (name === "Clob") continue;
  for (const o of [output, apiOut])
    check(
      o,
      `write${name}(${type})`,
      sink(o) + `a.write${name}(${value});`,
      read
        ? `new ${input}(v.toArray(),java.util.Map.of()).read${name}()${read}`
        : "v.get(0)"
    );
}
for (const o of [input, apiIn]) {
  check(
    o,
    "wasNull()",
    source(o, 'null,"end"') +
      "a.readString();boolean missing=a.wasNull();a.readString();",
    'missing+"/"+a.wasNull()'
  );
  check(o, "readObject()", source(o, '"raw"'), "a.readObject()");
  for (const [name, value] of [
    ["AsciiStream", "new java.io.ByteArrayInputStream(new byte[]{65,66})"],
    ["BinaryStream", "new java.io.ByteArrayInputStream(new byte[]{-1,1})"],
    ["CharacterStream", 'new java.io.StringReader("read")']
  ])
    check(o, `read${name}()`, source(o, value), `a.read${name}().read()`);
}
