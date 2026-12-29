import type { Case } from "./cases.ts";

// Receivers obtained from factories and views retain their declared return
// types. Exercise the public contracts directly, including mutations made
// after acquiring an entry or iterator.
export const accessors: Case[] = [];

function add(api: string, setup: string, expression: string) {
  accessors.push({
    api,
    id: "accessor-" + api,
    section: "",
    batch: true,
    setup,
    expression
  });
}

const map =
  'var m=new java.util.TreeMap<String,String>();m.put("m","one");m.put("a","two");var e=m.firstEntry();m.put("a","other");';
for (const method of ["getKey", "getValue"]) {
  add(`java.util.Map.Entry.${method}()`, map, `e.${method}()`);
}
const entry = "java.util.Map.Entry";
const pair = `${entry}<String,String> a=new java.util.AbstractMap.SimpleEntry<String,String>("az","pear");`;
add(`${entry}.setValue(java.lang.Object)`, pair, 'a.setValue("kiwi")+"/"+a.getValue()');
add(
  `${entry}.hashCode()`,
  pair + 'int before=a.hashCode();a.setValue("plum");',
  'before+"/"+a.hashCode()'
);
add(
  `${entry}.equals(java.lang.Object)`,
  pair,
  'a.equals(java.util.Map.entry("az","pear"))+"/"+a.equals(java.util.Map.entry("az","fig"))'
);
add(
  `${entry}.copyOf(${entry})`,
  pair +
    `var b=${entry}.copyOf(a);a.setValue("other");boolean rejected=false;try{b.setValue("wrong");}catch(UnsupportedOperationException e){rejected=true;}`,
  'b.getKey()+"/"+b.getValue()+"/"+rejected'
);
for (const field of ["Key", "Value"]) {
  for (const custom of [false, true]) {
    const method = "comparingBy" + field;
    add(
      `${entry}.${method}(${custom ? "java.util.Comparator" : ""})`,
      pair +
        'var b=java.util.Map.entry("aaaa","z");' +
        (custom
          ? "java.util.Comparator<String> lengths=(x,y)->x.length()-y.length();"
          : "") +
        `java.util.Comparator cmp=${entry}.${method}(${custom ? "lengths" : ""});`,
      'cmp.compare(a,b)+"/"+cmp.compare(b,a)+"/"+cmp.compare(a,a)'
    );
  }
}
const vector = 'var v=new java.util.Vector<String>();v.add("one");v.add("two");';
add(
  "java.util.Enumeration.nextElement()",
  vector + "var e=v.elements();e.nextElement();",
  "e.nextElement()"
);
for (const method of ["hasNext", "next", "previous"]) {
  add(
    `java.util.ListIterator.${method}()`,
    vector + "var it=v.listIterator(1);",
    `it.${method}()`
  );
}
const pkg = "jdk.incubator.vector.";
const species = `var s=${pkg}IntVector.SPECIES_128;`;
for (const method of ["length", "elementSize", "vectorBitSize", "vectorByteSize"]) {
  add(`${pkg}VectorSpecies.${method}()`, species, `s.${method}()`);
}
const mask =
  species +
  `var bits=new boolean[]{false,true,false,false,true,true};var m=${pkg}VectorMask.fromArray(s,bits,1);bits[1]=false;`;
for (const [sig, expr] of [
  ["fromArray(jdk.incubator.vector.VectorSpecies,boolean[],int)", "m.toLong()"],
  ["toLong()", "m.toLong()"],
  ["length()", "m.length()"],
  ["laneIsSet(int)", 'm.laneIsSet(0)+"/"+m.laneIsSet(1)'],
  ["toArray()", 'm.toArray()[0]+"/"+m.toArray()[2]']
]) {
  add(`${pkg}VectorMask.${sig}`, mask, expr);
}
add("java.util.Locale.hashCode()", "", "java.util.Locale.CANADA_FRENCH.hashCode()");
const attributes =
  "var s=new javax.print.attribute.HashAttributeSet(new javax.print.attribute.standard.Copies(3));var a=s.toArray()[0];s.clear();";
add(
  "javax.print.attribute.Attribute.getCategory()",
  attributes,
  "a.getCategory()==javax.print.attribute.standard.Copies.class"
);
add("javax.print.attribute.Attribute.getName()", attributes, "a.getName()");
for (const [name, params, args, expr] of [
  ["JPanel", "boolean", "false", "a.isDoubleBuffered()"],
  ["JPopupMenu", "java.lang.String", '"Actions"', "a.getLabel()"],
  ["JSeparator", "int", "1", "a.getOrientation()"],
  ["JSplitPane", "int", "0", "a.getOrientation()"],
  [
    "JSplitPane",
    "int,boolean",
    "0,true",
    'a.getOrientation()+"/"+a.isContinuousLayout()'
  ],
  ["JTabbedPane", "int", "3", "a.getTabPlacement()"],
  ["JTabbedPane", "int,int", "4,1", 'a.getTabPlacement()+"/"+a.getTabLayoutPolicy()'],
  ["JToolBar", "int", "1", "a.getOrientation()"],
  ["JToolBar", "java.lang.String", '"Main"', "a.getName()"],
  [
    "JToolBar",
    "java.lang.String,int",
    '"Tools",1',
    'a.getName()+"/"+a.getOrientation()'
  ]
]) {
  add(
    `javax.swing.${name}.${name}(${params})`,
    `var a=new javax.swing.${name}(${args});`,
    expr
  );
}
