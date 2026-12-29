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
// Exercise inherited contracts through explicitly typed JDK references.
const implementations: Record<string, string> = {
  AbstractMap: "TreeMap",
  Map: "TreeMap",
  SortedMap: "TreeMap",
  NavigableMap: "TreeMap",
  SequencedMap: "LinkedHashMap",
  "concurrent.ConcurrentMap": "concurrent.ConcurrentHashMap",
  "concurrent.ConcurrentNavigableMap": "concurrent.ConcurrentSkipListMap",
  Set: "TreeSet",
  AbstractSet: "TreeSet",
  SortedSet: "TreeSet",
  NavigableSet: "TreeSet",
  SequencedSet: "LinkedHashSet"
};
for (const type of [
  ...Object.keys(implementations),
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
  const concrete = implementations[type];
  const target = concrete ? "java.util." + concrete : owner;
  const set = name.endsWith("Set");
  const params = set ? "<String>" : "<String,String>";
  const declared = concrete ? owner + params : "var";
  const create = (args: string) => `${declared} a=new ${target}${params}(${args});`;
  const seed = set
    ? 'a.add("z");a.add("b");a.add("k");a.add("b");'
    : 'a.put("z","zero");a.put("b","two");a.put("k","ten");a.put("b","second");';
  const init = create("") + seed;
  const other = set
    ? 'var b=new java.util.HashSet<String>();b.add("k");b.add("d");'
    : 'var b=new java.util.HashMap<String,String>();b.put("k","new");b.put("d","four");';
  function check(signature: string, expression: string, setup = init) {
    const api = owner + "." + signature;
    if (inventory.has(api) && !(concrete && signature.startsWith(name + "("))) {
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
    init + create("").replace(" a=", " b=")
  );
  check(`remove(${obj})`, `a.remove("k")+"/"+a.remove("k")+"/"+${inspect}`);
  check(`equals(${obj})`, 'a.equals(b)+"/"+a.equals(a)', init + other);
  check("hashCode()", "a.hashCode()");
  if (/^(Linked)?Hash(Map|Set)$/.test(name)) {
    const factory = `${owner}.new${name}`;
    check(
      `new${name}(int)`,
      `rejected+"/"+${inspect}`,
      `var a=${factory}(3);` +
        seed +
        `boolean rejected=false;try{${factory}(-1);}catch(IllegalArgumentException e){rejected=true;}`
    );
  }
  if (name === "ConcurrentHashMap") {
    for (const size of ["", "4"]) {
      check(
        `newKeySet(${size ? "int" : ""})`,
        'v.add("b")+"/"+v.add("z")+"/"+v.size()+"/"+v.getMappedValue()',
        `var v=${owner}.newKeySet(${size});v.add("b");`
      );
    }
    check(
      `keySet(${obj})`,
      'v.add("b")+"/"+v.add("x")+"/"+a.get("b")+"/"+a.get("x")',
      init + 'var v=a.keySet("added");'
    );
  }
  if (set) {
    check(
      "spliterator()",
      'flags+"/"+size+"/"+seen[0]+"/"+s.tryAdvance(x->{seen[0]++;})',
      init +
        "var s=a.spliterator();int flags=s.characteristics();long size=s.getExactSizeIfKnown();int[] seen=new int[]{0};s.forEachRemaining(x->{seen[0]++;});"
    );
  }
  // Keep each observation tied to the overload declared by this owner.
  // Insert through the parent after obtaining the view, then mutate the view.
  const family = set ? "Set" : "Map";
  const first = set ? "first()" : "firstKey()";
  const last = set ? "last()" : "lastKey()";
  const insert = (receiver: string, key: string) =>
    set ? `${receiver}.add("${key}");` : `${receiver}.put("${key}","new");`;
  const has = set ? "contains" : "containsKey";
  for (const [method, signature, args, inside, outside] of [
    ["head", obj, '"k"', "d", "z"],
    ["head", `${obj},boolean`, '"k",true', "d", "z"],
    ["tail", obj, '"k"', "p", "b"],
    ["tail", `${obj},boolean`, '"k",false', "p", "b"],
    ["sub", pair, '"b","z"', "d", "a"],
    ["sub", `${obj},boolean,${obj},boolean`, '"b",false,"z",true', "d", "a"]
  ]) {
    const op = method + family;
    const added = method === "tail" ? "t" : "h";
    check(
      `${op}(${signature})`,
      `ends+"/"+rejected+"/"+a.${has}("${inside}")+"/"+a.${has}("${added}")+"/"+v.size()`,
      init +
        `var v=a.${op}(${args});` +
        insert("a", inside) +
        `var ends=v.${first}+"/"+v.${last}+"/"+v.size()+"/"+v.${has}("k");` +
        `v.remove("${inside}");` +
        insert("v", added) +
        `boolean rejected=false;try{${insert("v", outside)}}catch(IllegalArgumentException e){rejected=true;}`
    );
  }
  check(
    `descending${family}()`,
    `ends+"/"+a.${has}("k")+"/"+a.size()+"/"+v.${first}`,
    init +
      `var v=a.descending${family}();` +
      insert("a", "d") +
      `var w=v.sub${family}("z",false,"b",false);` +
      `var ends=v.${first}+"/"+w.${first}+"/"+w.${last}+"/"+w.${set ? "higher" : "higherKey"}("k");w.clear();`
  );
  check(
    "reversed()",
    `head+"/"+v.size()+"/"+a.${has}("b")+"/"+v.${set ? "getLast()" : "lastEntry().getKey()"}`,
    init +
      "var v=a.reversed();" +
      insert("a", "x") +
      `var head=v.${set ? "getFirst()" : "firstEntry().getKey()"};v.remove("b");`
  );
  if (!set) {
    for (const op of ["navigableKeySet", "descendingKeySet"]) {
      check(
        `${op}()`,
        'v.first()+"/"+v.last()+"/"+v.higher("d")+"/"+a.containsKey("k")+"/"+v.size()',
        init + `var v=a.${op}();a.put("d","four");v.remove("k");`
      );
    }
  }
  if (/^(Sorted|Tree|ConcurrentSkipList)/.test(name)) {
    for (const op of set ? ["addFirst", "addLast"] : ["putFirst", "putLast"]) {
      check(
        `${op}(${set ? obj : pair})`,
        `rejected+"/"+a.size()+"/"+a.${first}`,
        init +
          `boolean rejected=false;try{a.${op}(${set ? '"x"' : '"x","test"'});}catch(UnsupportedOperationException e){rejected=true;}`
      );
    }
    const custom =
      "java.util.Comparator<String> c=(x,y)->y.length()-x.length();" +
      create("c") +
      insert("a", "a") +
      insert("a", "bbbb") +
      insert("a", "cc") +
      insert("a", "dd");
    check(
      `${name}(java.util.Comparator)`,
      `a.${first}+"/"+a.${last}+"/"+a.size()+"/"+a.${has}("ff")+"/"+a.head${family}("qq").size()`,
      custom
    );
    check(
      "comparator()",
      '(a.comparator()==c)+"/"+a.comparator().compare("x","yyy")+"/"+(b.comparator()==null)',
      custom + create("").replace(" a=", " b=")
    );
    const sorted = `java.util.Sorted${family}`;
    check(
      `${name}(${sorted})`,
      `a.${first}+"/"+a.${last}+"/"+a.size()`,
      `${sorted}${params} b=new java.util.Tree${family}${params}();` +
        seed.replaceAll("a.", "b.") +
        create("b") +
        "b.clear();"
    );
  }
  if (!concrete) {
    check(
      "clone()",
      'independent+"/"+copy.equals(a)+"/"+a.size()',
      init +
        'var copy=a.clone();boolean independent=copy!=a&&copy.equals(a);a.remove("k");'
    );
  }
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
    if (name === "LinkedHashSet" || name === "SequencedSet") {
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
    if (name === "LinkedHashMap" || name === "SequencedMap") {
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

// Additions on a mapped concurrent key set must preserve existing values.
const concurrent = "java.util.concurrent.ConcurrentHashMap";
const keySetup = `var a=new ${concurrent}<String,String>();a.put("a","old");var v=a.keySet("new");`;

function keyView(method: string, expression: string, setup = keySetup) {
  const api = `${concurrent}.KeySetView.${method}`;
  maps.push({ api, id: "map-" + api, section: "", setup, expression, batch: true });
}

keyView(`add(${obj})`, 'v.add("a")+"/"+v.add("x")+"/"+a.get("x")+"/"+a.get("a")');
const extraKeys = 'var b=new java.util.HashSet<String>();b.add("a");b.add("b");';
keyView(
  "addAll(java.util.Collection)",
  'v.addAll(b)+"/"+v.addAll(b)+"/"+a.get("b")+"/"+a.get("a")',
  keySetup + extraKeys
);
keyView(`contains(${obj})`, 'v.contains("a")+"/"+v.contains("x")');
keyView(
  `equals(${obj})`,
  'before+"/"+v.equals(b)',
  keySetup + extraKeys + 'boolean before=v.equals(b);a.put("b","other");'
);
keyView("getMappedValue()", 'v.getMappedValue()+"/"+a.keySet().getMappedValue()');
keyView("hashCode()", "v.hashCode()", keySetup + 'a.put("b","two");');
keyView(
  "iterator()",
  'first+"/"+it.hasNext()+"/"+a.size()',
  keySetup + "var it=v.iterator();var first=it.next();it.remove();"
);
keyView(`remove(${obj})`, 'v.remove("a")+"/"+v.remove("a")+"/"+a.size()');
keyView(
  "forEach(java.util.function.Consumer)",
  "n[0]",
  keySetup +
    'a.put("bb","two");int[] n=new int[]{0};java.util.function.Consumer<String> f=x->{n[0]+=x.length();};v.forEach(f);'
);
keyView(
  "spliterator()",
  's.characteristics()+"/"+s.getExactSizeIfKnown()+"/"+n[0]',
  `var v=${concurrent}.newKeySet();v.add("a");v.add("b");var s=v.spliterator();int[] n=new int[]{0};s.forEachRemaining(x->{n[0]++;});`
);
