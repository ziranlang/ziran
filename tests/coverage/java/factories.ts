import type { Case } from "./cases.ts";

export const factories: Case[] = [];
const util = "java.util.",
  obj = "java.lang.Object",
  collections = util + "Collections";

function add(owner: string, signature: string, expression: string, setup = "") {
  const api = owner + "." + signature;
  factories.push({
    api,
    id: "factory-" + api,
    batch: true,
    section: "",
    expression,
    setup
  });
}

for (const type of ["List", "Set", "Map"]) {
  const owner = util + type,
    map = type === "Map",
    list = type === "List";
  for (let n = 0; n <= (map ? 10 : 11); n++) {
    const args = Array.from({ length: n }, (_, i) =>
      map ? `"k${i}","v${i}"` : `"v${i}"`
    ).join(",");
    const sig =
      n === 11
        ? obj + "[]"
        : Array(n * (map ? 2 : 1))
            .fill(obj)
            .join(",");
    const observation =
      n === 0
        ? "a.isEmpty()"
        : `a.size()+"/"+` +
          (map
            ? `a.get("k${n - 1}")`
            : list
              ? `a.get(${n - 1})`
              : `a.contains("v${n - 1}")`);
    add(owner, `of(${sig})`, observation, `var a=${owner}.of(${args});`);
  }
  const setup = map
    ? 'var b=new java.util.HashMap<String,String>();b.put("x","one");'
    : 'var b=new java.util.ArrayList<String>();b.add("pear");b.add("pear");';
  add(
    owner,
    `copyOf(${util + (map ? "Map" : "Collection")})`,
    map ? 'a.get("x")' : 'a.size()+"/"+a.contains("pear")',
    setup + `var a=${owner}.copyOf(b);b.clear();`
  );
  add(
    collections,
    "EMPTY_" + type.toUpperCase(),
    collections + ".EMPTY_" + type.toUpperCase() + ".isEmpty()"
  );
  for (const suffix of type === "List"
    ? ["List"]
    : [type, "Sorted" + type, "Navigable" + type]) {
    add(collections, `empty${suffix}()`, `${collections}.empty${suffix}().isEmpty()`);
  }
  const single = list ? "singletonList" : map ? "singletonMap" : "singleton";
  add(
    collections,
    `${single}(${map ? obj + "," + obj : obj})`,
    `${collections}.${single}(${map ? '"pear","lime"' : '"pear"'}).${map ? 'get("pear")' : 'contains("pear")'}`
  );
}
add(
  util + "Map",
  `entry(${obj},${obj})`,
  'a.getKey()+"/"+a.getValue()',
  'var a=java.util.Map.entry("one","two");'
);
add(
  util + "Map",
  "ofEntries(java.util.Map.Entry[])",
  'a.size()+"/"+a.get("k")',
  'var a=java.util.Map.ofEntries(java.util.Map.entry("x","y"),java.util.Map.entry("k","v"));'
);
add(
  collections,
  `nCopies(int,${obj})`,
  'a.size()+"/"+a.get(2)',
  'var a=java.util.Collections.nCopies(4,"lime");'
);
const list = util + "List",
  coll = util + "Collection",
  cmp = util + "Comparator";
const base =
  'var a=new java.util.ArrayList<String>();a.add("fig");a.add("pear");a.add("fig");a.add("lime");';
const extra = 'var b=new java.util.ArrayList<String>();b.add("fig");b.add("lime");';

function op(name: string, params: string, args: string, mutate = false, setup = base) {
  const call = `${collections}.${name}(a${args ? "," + args : ""})`;
  add(
    collections,
    `${name}(${params})`,
    mutate ? "a.toString()" : call,
    setup + (mutate ? call + ";" : "")
  );
}

for (const name of ["indexOfSubList", "lastIndexOfSubList", "copy", "disjoint"]) {
  op(
    name,
    name === "disjoint" ? `${coll},${coll}` : `${list},${list}`,
    "b",
    name === "copy",
    base + extra
  );
}
for (const [name, t, args] of [
  ["fill", obj, '"apple"'],
  ["reverse", "", ""],
  ["swap", "int,int", "0,3"],
  ["rotate", "int", "-1"],
  ["replaceAll", obj + "," + obj, '"fig","plum"'],
  ["addAll", obj + "[]", '"mint","rose"']
]) {
  op(name, (name === "addAll" ? coll : list) + (t ? "," + t : ""), args, true);
}
op("frequency", coll + "," + obj, '"fig"');
for (const custom of [false, true]) {
  const suffix = custom ? "," + cmp : "",
    arg = custom ? "c" : "",
    init =
      base +
      (custom ? "java.util.Comparator<String> c=(x,y)->y.length()-x.length();" : "");
  for (const name of ["max", "min"]) {
    op(name, coll + suffix, arg, false, init);
  }
  op("sort", list + suffix, arg, true, init);
  op(
    "binarySearch",
    list + "," + obj + suffix,
    '"lime"' + (custom ? ",c" : ""),
    false,
    init + `java.util.Collections.sort(a${custom ? ",c" : ""});`
  );
}
for (const [method, probe] of [
  ["emptyEnumeration", "hasMoreElements"],
  ["emptyIterator", "hasNext"],
  ["emptyListIterator", "hasPrevious"]
]) {
  add(collections, method + "()", `${collections}.${method}().${probe}()`);
}
add(
  collections,
  `enumeration(${coll})`,
  'e.nextElement()+"/"+e.hasMoreElements()',
  base + "var e=java.util.Collections.enumeration(a);"
);
add(
  collections,
  "list(java.util.Enumeration)",
  "java.util.Collections.list(e).toString()",
  base + "var e=java.util.Collections.enumeration(a);"
);
