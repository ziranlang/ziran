import type { Case } from "./cases.ts";

export const properties: Case[] = [];
const obj = "java.lang.Object",
  str = "java.lang.String",
  pair = obj + "," + obj;

function add(type: string, sig: string, setup: string, expression: string) {
  const api = "java.util." + type + "." + sig;
  properties.push({
    api,
    id: "dictionary-" + api,
    setup,
    expression,
    section: "",
    batch: true
  });
}

const empty = "var a=new java.util.Properties();";
const init = empty + 'a.setProperty("fruit","pear");';
const defaults =
  'var d=new java.util.Properties();d.setProperty("fruit","fig");d.setProperty("tree","oak");var a=new java.util.Properties(d);a.setProperty("fruit","pear");';

function prop(sig: string, expr: string, more = "", base = init) {
  add("Properties", sig, base + more, expr);
}

prop("Properties()", "a.size()");
prop("Properties(int)", "a.size()", "", "var a=new java.util.Properties(17);");
prop(
  "Properties(java.util.Properties)",
  'a.getProperty("tree")+a.getProperty("fruit")',
  "",
  defaults
);
prop(`getProperty(${str})`, 'a.getProperty("tree")', "", defaults);
prop(`getProperty(${str},${str})`, 'a.getProperty("absent","none")', "", defaults);
prop(`setProperty(${str},${str})`, 'a.setProperty("fruit","lime")');
prop(
  "propertyNames()",
  "count",
  "var e=a.propertyNames();int count=0;while(e.hasMoreElements()){e.nextElement();count++;}",
  defaults
);
prop(
  "stringPropertyNames()",
  's.contains("tree") && s.contains("fruit") && s.size()==2',
  'var s=a.stringPropertyNames();a.setProperty("late","later");',
  defaults
);
prop("clear()", 'a.getProperty("fruit")', "a.clear();", defaults);
prop("clone()", "a.equals(a.clone())");
prop("toString()", "a.toString()");
prop("hashCode()", "a.hashCode()");
prop(
  `equals(${obj})`,
  "a.equals(b)",
  'var b=new java.util.Properties();b.put("fruit","pear");'
);
for (const name of ["keySet", "values", "entrySet"]) {
  prop(name + "()", "s.size()", `var s=a.${name}();a.setProperty("berry","red");`);
}
for (const name of ["contains", "containsValue", "containsKey"]) {
  prop(`${name}(${obj})`, `a.${name}("${name === "containsKey" ? "fruit" : "pear"}")`);
}
prop("putAll(java.util.Map)", 'a.getProperty("tree")', "a.putAll(d);", defaults);
prop(`putIfAbsent(${pair})`, 'a.putIfAbsent("fruit","apple")');
prop(`getOrDefault(${pair})`, 'a.getOrDefault("berry","none")');
prop(`remove(${pair})`, 'a.remove("fruit","apple")');
prop(`replace(${pair})`, 'a.replace("fruit","orange")');
prop(`replace(${pair},${obj})`, 'a.replace("fruit","pear","orange")');
for (const type of [
  "Properties",
  "Dictionary",
  "Hashtable",
  "concurrent.ConcurrentHashMap"
]) {
  const decl = type === "Dictionary" ? "java.util.Dictionary<String,String>" : "var";
  const seed =
    type === "Properties"
      ? init
      : `${decl} a=new java.util.${type === "Dictionary" ? "Hashtable" : type}<String,String>();a.put("fruit","pear");`;
  for (const op of ["keys", "elements"]) {
    add(type, op + "()", seed, `a.${op}().nextElement()`);
  }
  if (type === "Dictionary" || type === "Properties") {
    for (const [sig, expr] of [
      ["size()", "a.size()"],
      ["isEmpty()", "a.isEmpty()"],
      [`get(${obj})`, 'a.get("fruit")'],
      [`put(${pair})`, 'a.put("fruit","plum")'],
      [`remove(${obj})`, 'a.remove("fruit")']
    ]) {
      add(type, sig, seed, expr);
    }
  }
}
for (const name of ["SimpleEntry", "SimpleImmutableEntry"]) {
  const type = "AbstractMap." + name,
    create = "new java.util." + type + "<String,String>",
    seed = `var a=${create}("food","pear");`;
  for (const [sig, expr] of [
    [`${name}(${pair})`, "a.toString()"],
    [`${name}(java.util.Map.Entry)`, `${create}(a).toString()`],
    ["getKey()", "a.getKey()"],
    ["getValue()", "a.getValue()"],
    ["toString()", "a.toString()"],
    ["hashCode()", "a.hashCode()"],
    [`equals(${obj})`, 'a.equals(java.util.Map.entry("food","pear"))']
  ]) {
    add(type, sig, seed, expr);
  }
  if (name === "SimpleEntry") {
    add(type, `setValue(${obj})`, seed, 'a.setValue("fig")+"/"+a.getValue()');
  }
}
for (const name of [
  "Set",
  "NavigableSet",
  "HashSet",
  "TreeSet",
  "concurrent.ConcurrentSkipListSet",
  "concurrent.CopyOnWriteArraySet"
]) {
  const iface = name === "Set" || name === "NavigableSet";
  const seed = `${iface ? "java.util." + name + "<String>" : "var"} a=new java.util.${iface ? "TreeSet" : name}<String>();a.add("lime");`;
  add(name, "iterator()", seed, "a.iterator().next()");
  if (["TreeSet", "NavigableSet", "concurrent.ConcurrentSkipListSet"].includes(name)) {
    add(
      name,
      "descendingIterator()",
      seed + 'a.add("pear");',
      "a.descendingIterator().next()"
    );
  }
}
const list = 'var a=new java.util.Vector<String>();a.add("fig");a.add("pear");',
  cursor = list + "var i=a.listIterator(1);";
add("Enumeration", "asIterator()", list, "a.elements().asIterator().next()");
add("Enumeration", "hasMoreElements()", list, "a.elements().hasMoreElements()");
for (const op of ["hasPrevious", "nextIndex", "previousIndex"]) {
  add("ListIterator", op + "()", cursor, `i.${op}()`);
}
for (const type of ["Iterator", "ListIterator"]) {
  add(
    type,
    "remove()",
    list +
      `var i=a.${type === "Iterator" ? "iterator" : "listIterator"}();i.next();i.remove();`,
    "a.toString()+i.next()"
  );
}
add(
  "ListIterator",
  `set(${obj})`,
  cursor + 'i.previous();i.set("melon");',
  "a.toString()"
);
add(
  "ListIterator",
  `add(${obj})`,
  cursor + 'i.add("melon");',
  "a.toString()+i.previous()"
);
add(
  "Iterator",
  "forEachRemaining(java.util.function.Consumer)",
  list +
    "var i=a.iterator();i.next();int[] n=new int[]{0};java.util.function.Consumer<String> f=s->{n[0]+=s.length();};i.forEachRemaining(f);",
  "n[0]"
);
