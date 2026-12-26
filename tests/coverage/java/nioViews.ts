import type { Case } from "./cases.ts";

export const nioViews: Case[] = [];
const byte = "java.nio.ByteBuffer",
  order = "java.nio.ByteOrder",
  little = `${order}.LITTLE_ENDIAN`,
  init = `var b=${byte}.allocate(20);b.position(1);b.order(${little});`;

function add(api: string, setup: string, expression: string) {
  nioViews.push({
    api,
    section: "",
    id: `nio-view-${api}`,
    batch: true,
    setup,
    expression
  });
}

add(
  `${byte}.order()`,
  init,
  'b.order().toString()+"/"+b.duplicate().order().toString()'
);
add(`${byte}.order(${order})`, init + "b.putInt(16909060);", 'b.get(1)+"/"+b.get(4)');
add(`${order}.toString()`, "", `${order}.BIG_ENDIAN.toString()`);
add(`${order}.nativeOrder()`, "", `${order}.nativeOrder().toString()`);
for (const [kind, type, value, width] of [
  ["Char", "char", "(char)4660", 2],
  ["Short", "short", "(short)-4321", 2],
  ["Int", "int", "-123456789", 4],
  ["Long", "long", "-4294967297L", 8],
  ["Float", "float", "-12.5f", 4],
  ["Double", "double", "123.125", 8]
] as const) {
  const observed = (expr: string) =>
    kind === "Long" ? `(${expr}==${value})` : `(int)(${expr}*8)`;
  for (const absolute of [true, false]) {
    const arg = absolute ? "3" : "",
      index = absolute ? 3 : 1;
    add(
      `${byte}.put${kind}(${absolute ? "int," : ""}${type})`,
      init + `b.put${kind}(${absolute ? "3," : ""}${value});`,
      `b.position()+"/"+b.get(${index})+"/"+b.get(${index + width - 1})`
    );
    add(
      `${byte}.get${kind}(${absolute ? "int" : ""})`,
      init + `b.put${kind}(${index},${value});`,
      `${observed(`b.get${kind}(${arg})`)}+"/"+b.position()`
    );
  }
  const view =
    init + `var v=b.as${kind}Buffer();b.order(${order}.BIG_ENDIAN);v.put(${value});`;
  add(
    `${byte}.as${kind}Buffer()`,
    view,
    `v.capacity()+"/"+v.position()+"/"+b.position()+"/"+b.get(1)+"/"+${observed("v.duplicate().get(0)")}+"/"+v.hasArray()`
  );
  add(`java.nio.${kind}Buffer.order()`, view, "v.slice().order().toString()");
}
const chars = "java.nio.CharBuffer",
  book = `var c=${chars}.wrap("abcdef",1,5);`;
for (const [sig, expr] of [
  [
    "wrap(java.lang.CharSequence,int,int)",
    'c.toString()+"/"+c.capacity()+"/"+c.isReadOnly()'
  ],
  ["length()", "c.length()"],
  ["isEmpty()", 'c.isEmpty()+"/"+c.position(5).isEmpty()'],
  ["charAt(int)", "(int)c.charAt(1)"],
  ["subSequence(int,int)", 'c.subSequence(1,3).toString()+"/"+c.position()']
]) {
  add(`${chars}.${sig}`, book, expr);
}
add(
  `${chars}.wrap(java.lang.CharSequence)`,
  `var c=${chars}.wrap("abc");`,
  'c.toString()+"/"+c.hasArray()'
);
add(
  `${chars}.read(java.nio.CharBuffer)`,
  book +
    `var d=${chars}.allocate(2);int count=0;try{count=c.read(d);}catch(Exception e){count=-2;}`,
  'count+"/"+d.flip().toString()+"/"+c.toString()'
);
for (const [sig, call] of [
  ["put(java.lang.String)", 'put("abc")'],
  ["put(java.lang.String,int,int)", 'put("abcdef",2,5)'],
  ["append(char)", "append('Q')"],
  ["append(java.lang.CharSequence)", 'append("def")'],
  ["append(java.lang.CharSequence,int,int)", 'append("abcdef",1,4)']
]) {
  add(
    `${chars}.${sig}`,
    `var c=${chars}.allocate(8);c.${call};`,
    "c.flip().toString()"
  );
}
// The Java frontend supports exact long literals and inferred arrays. Use
// values wider than int throughout, including overlapping transfers.
const longs = "java.nio.LongBuffer";
const seed = `var b=${longs}.allocate(5);b.put(4294967297L);b.put(-8589934595L);b.put(9007199254740991L);b.flip();b.position(1);`;

function wide(sig: string, expr: string, extra = "", setup = seed) {
  add(`${longs}.${sig}`, setup + extra, expr);
}

wide("allocate(int)", 'b.capacity()+"/"+b.get(4)', `var b=${longs}.allocate(5);`, "");
wide("array()", "b.array()[1]==-8589934595L");
wide("arrayOffset()", "b.slice().arrayOffset()");
wide("hasArray()", 'b.hasArray()+"/"+b.asReadOnlyBuffer().hasArray()');
wide("isDirect()", "b.isDirect()");
wide("asReadOnlyBuffer()", "b.asReadOnlyBuffer().isReadOnly()");
wide("duplicate()", "b.duplicate().position(2).get()==9007199254740991L");
wide("get()", '(b.get()==-8589934595L)+"/"+b.position()');
wide("get(int)", '(b.get(2)==9007199254740991L)+"/"+b.position()');
wide("put(long)", '(b.get(1)==-4294967299L)+"/"+b.position()', "b.put(-4294967299L);");
wide(
  "put(int,long)",
  '(b.get(0)==4294967299L)+"/"+b.position()',
  "b.put(0,4294967299L);"
);
wide("hashCode()", "b.hashCode()");
wide("toString()", "b.toString()");
wide("equals(java.lang.Object)", "b.equals(b.slice())");
wide(`compareTo(${longs})`, "b.compareTo(b.slice(2,1))");
wide(`mismatch(${longs})`, "b.mismatch(b.slice(1,1))");
for (const [sig, call] of [
  ["mark()", "mark().position(2).reset()"],
  ["reset()", "mark().get();b.reset()"],
  ["flip()", "flip()"],
  ["clear()", "clear()"],
  ["limit(int)", "limit(0)"],
  ["position(int)", "position(2)"],
  ["rewind()", "rewind()"],
  ["compact()", "compact()"]
]) {
  wide(
    sig,
    'b.position()+"/"+b.limit()+"/"+(b.array()[0]==-8589934595L)',
    `b.${call};`
  );
}
for (const [sig, call] of [
  ["slice()", "b.slice()"],
  ["slice(int,int)", "b.slice(1,1)"],
  ["wrap(long[])", `${longs}.wrap(b.array())`],
  ["wrap(long[],int,int)", `${longs}.wrap(b.array(),1,2)`]
]) {
  wide(
    sig,
    'a.capacity()+"/"+a.position()+"/"+a.limit()+"/"+(a.get()==-8589934595L)',
    `var a=${call};`
  );
}
wide(
  `put(${longs})`,
  'a.position()+"/"+b.position()+"/"+(a.get(0)==-8589934595L)',
  "var a=b.duplicate().clear();a.put(b);"
);
wide(
  `put(int,${longs},int,int)`,
  'b.position()+"/"+(b.get(2)==-8589934595L)',
  "b.put(1,b,0,2);"
);
for (const absolute of [false, true]) {
  for (const range of [false, true]) {
    const sig = (absolute ? "int," : "") + "long[]" + (range ? ",int,int" : "");
    const args = (absolute ? "0," : "") + "a" + (range ? ",1,1" : "");
    const dst = `var a=${longs}.allocate(2).array();`;
    wide(
      `get(${sig})`,
      `b.position()+"/"+(a[${range ? 1 : 0}]==${absolute ? "4294967297L" : "-8589934595L"})`,
      dst + `b.get(${args});`
    );
    wide(
      `put(${sig})`,
      `b.position()+"/"+(b.get(${absolute ? 0 : 1})==4294967300L)`,
      dst + `a[${range ? 1 : 0}]=4294967300L;b.put(${args});`
    );
  }
}
add(
  "java.nio.ByteBuffer.alignmentOffset(int,int)",
  "var a=java.nio.ByteBuffer.allocate(20).slice(3,10);",
  'a.alignmentOffset(2,8)+"/"+a.alignmentOffset(6,4)'
);
add(
  "java.nio.ByteBuffer.alignedSlice(int)",
  "var a=java.nio.ByteBuffer.allocate(24).slice(3,18);a.position(2);var v=a.alignedSlice(8);v.putInt(16909060);",
  'v.capacity()+"/"+v.arrayOffset()+"/"+a.get(5)+"/"+a.position()'
);
add(
  "java.nio.CharBuffer.toString()",
  'var a=java.nio.ByteBuffer.allocate(9).asCharBuffer();a.put("abc");a.flip();a.get();',
  "a.toString()"
);
const baseInit =
  "var data=new int[]{1,2,3,4,5,6};var b=java.nio.IntBuffer.wrap(data,1,4);";
for (const method of [
  "capacity",
  "hasRemaining",
  "isReadOnly",
  "limit",
  "position",
  "remaining"
]) {
  add(`java.nio.Buffer.${method}()`, baseInit, `b.${method}()`);
}
