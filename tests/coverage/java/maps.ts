import fs from "node:fs";
import type { Case } from "./cases.ts";

export const maps: Case[] = [];
const inventory = new Set<string>(
  JSON.parse(
    fs.readFileSync(new URL("./inventory.json", import.meta.url), "utf8")
  ).features.map((x: { name: string }) => x.name)
);
const obj = "java.lang.Object";
const pair = obj + "," + obj;
for (const type of [
  "HashMap",
  "LinkedHashMap",
  "TreeMap",
  "Hashtable",
  "concurrent.ConcurrentHashMap",
  "concurrent.ConcurrentSkipListMap",
  "HashSet",
  "LinkedHashSet",
  "TreeSet",
  "concurrent.CopyOnWriteArraySet",
  "concurrent.ConcurrentSkipListSet"
]) {
  const name = type.split(".").at(-1)!;
  const owner = "java.util." + type;
  const set = name.endsWith("Set");
  const create = (args: string) =>
    `var a=new ${owner}<${set ? "String" : "String,String"}>(${args});`;
  const seed = set
    ? 'a.add("z");a.add("b");a.add("k");a.add("b");'
    : 'a.put("z","zero");a.put("b","two");a.put("k","ten");a.put("b","second");';
  const init = create("") + seed;
  const other = set
    ? 'var b=new java.util.HashSet<String>();b.add("k");b.add("d");'
    : 'var b=new java.util.HashMap<String,String>();b.put("k","new");b.put("d","four");';
  function check(signature: string, expression: string, setup = init) {
    const api = owner + "." + signature;
    if (inventory.has(api)) {
      maps.push({ api, id: "map-" + api, section: "", setup, expression, batch: true });
    }
  }
  const inspect = set
    ? 'a.size()+"/"+a.contains("k")+"/"+a.contains("d")'
    : 'a.size()+"/"+a.get("k")+"/"+a.get("d")';
  for (const [sig, args] of [
    ["", ""],
    ["int", "8"],
    ["int,float", "8,0.75f"],
    ["int,float,boolean", "8,0.75f,true"],
    ["int,float,int", "8,0.75f,2"],
    [set ? "java.util.Collection" : "java.util.Map", "b"]
  ]) {
    check(
      `${name}(${sig})`,
      inspect,
      (args === "b" ? other : "") + create(args) + seed
    );
  }
  check("clear()", inspect, init + "a.clear();");
  check("size()", "a.size()");
  check(
    "isEmpty()",
    'a.isEmpty()+"/"+b.isEmpty()',
    init + create("").replace("var a=", "var b=")
  );
  check(`remove(${obj})`, `a.remove("k")+"/"+a.remove("k")+"/"+${inspect}`);
  check(`equals(${obj})`, 'a.equals(b)+"/"+a.equals(a)', init + other);
  check("hashCode()", "a.hashCode()");
  if (set) {
    check(`add(${obj})`, 'a.add("k")+"/"+a.add("d")+"/"+a.size()');
    check(`contains(${obj})`, 'a.contains("k")+"/"+a.contains("d")');
    for (const op of ["addAll", "removeAll", "retainAll", "containsAll"]) {
      check(`${op}(java.util.Collection)`, `a.${op}(b)+"/"+${inspect}`, init + other);
    }
    for (const op of [
      "first",
      "last",
      "getFirst",
      "getLast",
      "pollFirst",
      "pollLast",
      "removeFirst",
      "removeLast"
    ]) {
      check(op + "()", `a.${op}()+"/"+a.size()`);
    }
    if (name === "LinkedHashSet") {
      for (const op of ["addFirst", "addLast"]) {
        check(
          `${op}(${obj})`,
          'a.getFirst()+"/"+a.getLast()+"/"+a.size()',
          init + `a.${op}("b");`
        );
      }
    }
    for (const op of ["ceiling", "floor", "lower", "higher"]) {
      check(`${op}(${obj})`, `a.${op}("k")+"/"+a.${op}("l")`);
    }
    check(
      "toArray()",
      'v.length+"/"+(v[0]!=null)+"/"+(v[2]!=null)',
      init + "var v=a.toArray();"
    );
    check(
      `toArray(${obj}[])`,
      '(v==dst)+"/"+v[3]+"/"+v.length',
      init + 'String[] dst=new String[]{"v","w","x","y"}; var v=a.toArray(dst);'
    );
    continue;
  }
  for (const op of ["containsKey", "get", "containsValue", "contains"]) {
    const key = op === "containsValue" || op === "contains" ? "second" : "b";
    check(`${op}(${obj})`, `a.${op}("${key}")+"/"+a.${op}("missing")`);
  }
  for (const op of ["put", "putIfAbsent", "replace", "getOrDefault"]) {
    check(
      `${op}(${pair})`,
      `a.${op}("k","other")+"/"+a.${op}("d","four")+"/"+${inspect}`
    );
  }
  check(
    `remove(${pair})`,
    `a.remove("k","not ten")+"/"+a.remove("k","ten")+"/"+${inspect}`
  );
  check(
    `replace(${pair},${obj})`,
    `a.replace("k","v","w")+"/"+a.replace("k","ten","eleven")+"/"+a.get("k")`
  );
  check("putAll(java.util.Map)", inspect, init + other + "a.putAll(b);");
  check("mappingCount()", "a.mappingCount()");
  for (const op of ["putFirst", "putLast"]) {
    if (name === "LinkedHashMap") {
      check(
        `${op}(${pair})`,
        `a.${op}("b","replaced")+"/"+a.firstEntry().getKey()+"/"+a.lastEntry().getKey()`
      );
    }
  }
  for (const op of [
    "keySet",
    "entrySet",
    "values",
    "sequencedValues",
    "sequencedKeySet",
    "sequencedEntrySet"
  ]) {
    check(
      `${op}()`,
      'v.size()+"/"+v.isEmpty()',
      init + `var v=a.${op}();a.remove("b");`
    );
  }
  for (const op of [
    "firstKey",
    "lastKey",
    "firstEntry",
    "lastEntry",
    "pollFirstEntry",
    "pollLastEntry"
  ]) {
    check(
      `${op}()`,
      `a.${op}()${op.endsWith("Entry") ? ".toString()" : ""}+"/"+a.size()`
    );
  }
  for (const op of ["floor", "ceiling", "lower", "higher"]) {
    for (const suffix of ["Key", "Entry"]) {
      const method = op + suffix;
      const render = suffix === "Entry" ? ".toString()" : "";
      check(
        `${method}(${obj})`,
        `a.${method}("k")${render}+"/"+a.${method}("l")${render}`
      );
    }
  }
  check("toString()", "a.toString()", create("") + 'a.put("k","value");');
}
