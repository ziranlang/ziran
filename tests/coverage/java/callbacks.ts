import fs from "node:fs";
import type { Case } from "./cases.ts";

export const callbacks: Case[] = [];
const inventory = new Set<string>(
  JSON.parse(
    fs.readFileSync(new URL("./inventory.json", import.meta.url), "utf8")
  ).features.map((x: { name: string }) => x.name)
);
const impl: Record<string, string> = {
  Map: "TreeMap",
  "concurrent.ConcurrentMap": "concurrent.ConcurrentHashMap",
  List: "ArrayList",
  Collection: "ArrayList"
};
for (const type of [
  ...Object.keys(impl),
  "ArrayList",
  "Vector",
  "LinkedList",
  "ArrayDeque",
  "HashMap",
  "TreeMap",
  "Hashtable",
  "LinkedHashMap",
  "HashSet",
  "LinkedHashSet",
  "TreeSet",
  ...[
    "ConcurrentHashMap",
    "ConcurrentSkipListMap",
    "CopyOnWriteArrayList",
    "CopyOnWriteArraySet",
    "ConcurrentSkipListSet",
    "LinkedTransferQueue",
    "ArrayBlockingQueue",
    "LinkedBlockingQueue",
    "LinkedBlockingDeque",
    "ConcurrentLinkedDeque",
    "ConcurrentLinkedQueue"
  ].map((n) => "concurrent." + n)
]) {
  const name = "java.util." + type,
    concrete = "java.util." + (impl[type] ?? type),
    map = type.endsWith("Map") || type === "Hashtable",
    params = map ? "<String,String>" : "<String>";
  const init =
    `${impl[type] ? name + params : "var"} a=new ${concrete}${params}(${type === "concurrent.ArrayBlockingQueue" ? 8 : ""});` +
    (map
      ? 'a.put("lime","green");a.put("fig","red");'
      : 'a.add("lime");a.add("fig");a.add("pear");');
  const pkg = "java.util.function.",
    obj = "java.lang.Object,";
  function check(
    sig: string,
    fn: string,
    body: string,
    op: string,
    expression: string
  ) {
    const api = name + "." + sig;
    if (!inventory.has(api)) {
      return;
    }
    const setup =
      init +
      "int[] seen=new int[]{0};" +
      (fn === "Comparator" ? "java.util." : pkg) +
      fn +
      "<String" +
      ",String".repeat(
        fn === "BiFunction" ? 2 : fn === "Function" || fn === "BiConsumer" ? 1 : 0
      ) +
      "> f=" +
      body +
      ";" +
      op +
      ";";
    callbacks.push({
      api,
      id: "callback-" + api,
      batch: true,
      section: "",
      expression,
      setup
    });
  }
  if (map) {
    const seen = 'a.get("lime")+"/"+a.get("fig")+"/"+a.get("plum")';
    check(
      `forEach(${pkg}BiConsumer)`,
      "BiConsumer",
      "(k,v)->{seen[0]+=k.length()*v.length();}",
      "a.forEach(f)",
      "seen[0]"
    );
    check(
      `replaceAll(${pkg}BiFunction)`,
      "BiFunction",
      '(k,v)->v+"-"+k',
      "a.replaceAll(f)",
      seen
    );
    check(
      `computeIfAbsent(${obj}${pkg}Function)`,
      "Function",
      'k->k+"!"',
      'a.computeIfAbsent("plum",f);a.computeIfAbsent("lime",f)',
      seen
    );
    for (const method of ["compute", "computeIfPresent"]) {
      check(
        `${method}(${obj}${pkg}BiFunction)`,
        "BiFunction",
        '(k,v)->v==null?k:v+"!"',
        `a.${method}("plum",f);a.${method}("fig",f)`,
        seen
      );
    }
    check(
      `merge(${obj}${obj}${pkg}BiFunction)`,
      "BiFunction",
      '(x,y)->x+"/"+y',
      'a.merge("lime","yellow",f);a.merge("plum","blue",f)',
      seen
    );
  } else {
    check(
      `forEach(${pkg}Consumer)`,
      "Consumer",
      "x->{seen[0]+=x.length();}",
      "a.forEach(f)",
      "seen[0]"
    );
    check(
      `removeIf(${pkg}Predicate)`,
      "Predicate",
      "x->x.length()==4",
      "boolean changed=a.removeIf(f)",
      'changed+"/"+a.size()+"/"+a.contains("fig")'
    );
    check(
      `replaceAll(${pkg}UnaryOperator)`,
      "UnaryOperator",
      'x->x+"!"',
      "a.replaceAll(f)",
      'a.get(0)+"/"+a.get(2)'
    );
    check(
      "sort(java.util.Comparator)",
      "Comparator",
      "(x,y)->x.length()-y.length()",
      "a.sort(f)",
      'a.get(0)+"/"+a.get(1)+"/"+a.get(2)'
    );
  }
}
