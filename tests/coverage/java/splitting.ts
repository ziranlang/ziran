import fs from "node:fs";
import type { Case } from "./cases.ts";

export const splitting: Case[] = [];
const inventory = new Set<string>(
  JSON.parse(
    fs.readFileSync(new URL("./inventory.json", import.meta.url), "utf8")
  ).features.map((f: { name: string }) => f.name)
);
const pkg = "java.util.",
  arrays = pkg + "Arrays",
  factory = pkg + "Spliterators",
  base = pkg + "stream.BaseStream",
  helper = pkg + "stream.StreamSupport";

function check(owner: string, sig: string, expr: string, setup = "") {
  const api = owner + "." + sig;
  if (inventory.has(api)) {
    splitting.push({
      api,
      id: "split-" + api,
      batch: true,
      section: "",
      setup,
      expression: expr
    });
  }
}

for (const k of ["Int", "Long", "Double", ""]) {
  const primitive = k.toLowerCase(),
    type = k ? primitive : "java.lang.Object",
    stream = pkg + "stream." + k + "Stream",
    src = stream + ".of(2,3,5,7)",
    split = pkg + "Spliterator" + (k ? ".Of" + k : ""),
    iter = pkg + "PrimitiveIterator.Of" + k;
  const a = k ? src + ".toArray()" : 'new String[]{"a","b","c","d"}',
    next = k ? "next" + k : "next";
  for (const range of [false, true]) {
    const args = range ? ",1,3" : "",
      sig = type + "[]" + (range ? ",int,int" : "");
    check(
      arrays,
      `spliterator(${sig})`,
      `${arrays}.spliterator(${a}${args}).estimateSize()`
    );
    check(
      arrays,
      `stream(${sig})`,
      `${arrays}.stream(${a}${args}).${k ? "sum()+0.5" : "findFirst().get()"}`
    );
    check(
      factory,
      `spliterator(${sig},int)`,
      `${factory}.spliterator(${a}${args},16).getExactSizeIfKnown()`
    );
  }
  check(
    factory,
    `empty${k}Spliterator()`,
    `${factory}.empty${k}Spliterator().estimateSize()`
  );
  check(
    factory,
    `iterator(${split})`,
    `${factory}.iterator(${src}.spliterator()).${next}()+0.5`
  );
  const name = k ? primitive + "Stream" : "stream";
  check(
    helper,
    `${name}(${split},boolean)`,
    `${helper}.${name}(${src}.spliterator(),false).skip(1).count()`
  );
  check(
    helper,
    `${name}(java.util.function.Supplier,int,boolean)`,
    `${helper}.${name}(()->${src}.spliterator(),17488,false).skip(2).count()`
  );
  check(stream, "spliterator()", src + ".spliterator().estimateSize()");
  const init = `var s=${src}.spliterator();`;
  check(
    split,
    "trySplit()",
    'pre.estimateSize()+"/"+s.estimateSize()',
    init + "var pre=s.trySplit();"
  );
  if (k) {
    for (const method of ["next", "next" + k]) {
      check(iter, method + "()", `${src}.iterator().${method}()+0.5`);
    }
  }
  for (const method of ["forEachRemaining", "tryAdvance"]) {
    const consumer = `java.util.function.${k}Consumer`,
      callback = `${k ? "(" + primitive + " x)" : "x"}->{sum[0]=sum[0]*10+(int)x;}`;
    check(
      split,
      `${method}(${consumer})`,
      "sum[0]",
      init + `int[] sum=new int[]{0};s.${method}(${callback});`
    );
    if (k && method === "forEachRemaining") {
      check(
        iter,
        `${method}(${consumer})`,
        "sum[0]",
        `int[] sum=new int[]{0};${src}.iterator().forEachRemaining(${callback});`
      );
    }
  }
  if (!k) {
    for (const m of ["estimateSize", "characteristics", "getExactSizeIfKnown"]) {
      check(split, m + "()", `s.${m}()`, init);
    }
    check(split, "hasCharacteristics(int)", "s.hasCharacteristics(80)", init);
    check(
      split,
      "getComparator()",
      "failed",
      init +
        "boolean failed=false;try{s.getComparator();}catch(Exception bad){failed=true;}"
    );
    check(base, "iterator()", src + ".iterator().next()");
    check(base, "spliterator()", src + ".spliterator().getExactSizeIfKnown()");
    check(base, "isParallel()", src + ".isParallel()");
    const close = `int[] a=new int[]{0};var s=${src}.onClose(()->{a[0]=a[0]+1;}).onClose(()->{a[0]=a[0]*3;});s.close();s.close();`;
    check(base, "close()", "a[0]", close);
    check(base, "onClose(java.lang.Runnable)", "a[0]", close);
  }
  const iterator = k ? iter : "java.util.Iterator";
  check(
    factory,
    `spliterator(${iterator},long,int)`,
    `${factory}.spliterator(${src}.iterator(),4,16).estimateSize()`
  );
  check(
    factory,
    `spliteratorUnknownSize(${iterator},int)`,
    `${factory}.spliteratorUnknownSize(${src}.iterator(),16).getExactSizeIfKnown()`
  );
}
