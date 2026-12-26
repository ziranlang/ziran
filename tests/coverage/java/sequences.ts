import fs from "node:fs";
import type { Case } from "./cases.ts";

export const sequences: Case[] = [];
const inventory = new Set<string>(
  JSON.parse(
    fs.readFileSync(new URL("./inventory.json", import.meta.url), "utf8")
  ).features.map((x: { name: string }) => x.name)
);
const collection = "java.util.Collection";
const obj = "java.lang.Object";
const seed = 'a.add("pear");a.add("lime");a.add("pear");a.add("kiwi");';
const extra = 'var b=new java.util.ArrayList<String>();b.add("pear");b.add("fig");';
// Exercise inherited contracts through explicitly typed JDK references.
const implementations: Record<string, string> = {
  Collection: "ArrayList",
  List: "ArrayList",
  AbstractList: "ArrayList",
  AbstractSequentialList: "LinkedList",
  AbstractCollection: "ArrayList",
  SequencedCollection: "LinkedList",
  Queue: "ArrayDeque",
  Deque: "ArrayDeque",
  AbstractQueue: "concurrent.ConcurrentLinkedQueue",
  "concurrent.BlockingQueue": "concurrent.LinkedBlockingQueue",
  "concurrent.BlockingDeque": "concurrent.LinkedBlockingDeque",
  "concurrent.TransferQueue": "concurrent.LinkedTransferQueue"
};
for (const type of [
  ...Object.keys(implementations),
  "ArrayList",
  "LinkedList",
  "Vector",
  "Stack",
  "ArrayDeque",
  "concurrent.ConcurrentLinkedDeque",
  "concurrent.ConcurrentLinkedQueue",
  "concurrent.LinkedBlockingDeque",
  "concurrent.LinkedBlockingQueue",
  "concurrent.LinkedTransferQueue",
  "concurrent.ArrayBlockingQueue",
  "concurrent.CopyOnWriteArrayList"
]) {
  const name = type.split(".").at(-1)!;
  const owner = "java.util." + type;
  const concrete = implementations[type];
  const target = concrete ? "java.util." + concrete : owner;
  const declared = concrete ? owner + "<String>" : "var";
  const create = (args: string) => `${declared} a=new ${target}<String>(${args});`;
  const init = create(name === "ArrayBlockingQueue" ? "8" : "") + seed;
  function check(signature: string, expression: string, setup = init) {
    const api = owner + "." + signature;
    if (inventory.has(api) && !(concrete && signature.startsWith(name + "("))) {
      sequences.push({
        api,
        id: "sequence-" + api,
        section: "",
        setup,
        expression,
        batch: true
      });
    }
  }
  for (const [sig, args] of [
    ["", ""],
    ["int", "8"],
    ["int,int", "8,3"],
    ["int,boolean", "8,true"],
    [collection, "b"],
    [`${obj}[]`, 'new String[]{"lime","pear"}'],
    [`int,boolean,${collection}`, "8,false,b"]
  ]) {
    check(
      `${name}(${sig})`,
      'a.size()+"/"+a.toString()',
      (args.includes("b") ? extra : "") + create(args) + 'a.add("kiwi");'
    );
  }
  for (const method of [
    "size",
    "isEmpty",
    "getFirst",
    "getLast",
    "firstElement",
    "lastElement",
    "element",
    "peek",
    "peekFirst",
    "peekLast",
    "empty",
    "capacity",
    "remainingCapacity",
    "hashCode",
    "toString"
  ]) {
    check(method + "()", `a.${method}()`);
  }
  for (const method of [
    "remove",
    "removeFirst",
    "removeLast",
    "poll",
    "pollFirst",
    "pollLast",
    "pop"
  ]) {
    check(method + "()", `a.${method}()+"/"+a.toString()`);
  }
  for (const method of ["get", "elementAt"]) {
    check(method + "(int)", `a.${method}(1)`);
  }
  for (const method of ["contains", "indexOf", "lastIndexOf", "search"]) {
    check(`${method}(${obj})`, `a.${method}("pear")+"/"+a.${method}("missing")`);
  }
  for (const method of ["indexOf", "lastIndexOf"]) {
    check(`${method}(${obj},int)`, `a.${method}("pear",1)`);
  }
  for (const method of [
    "add",
    "offer",
    "offerFirst",
    "offerLast",
    "addIfAbsent",
    "remove",
    "removeElement",
    "removeFirstOccurrence",
    "removeLastOccurrence"
  ]) {
    const arg = method.startsWith("remove") ? "pear" : "fig";
    check(
      `${method}(${obj})`,
      `a.${method}("${arg}")+"/"+a.${method}("${arg}")+"/"+a.toString()`
    );
  }
  for (const method of ["push", "addFirst", "addLast", "addElement"]) {
    check(`${method}(${obj})`, "a.toString()", init + `a.${method}("fig");`);
  }
  for (const method of ["clear", "removeAllElements"]) {
    check(`${method}()`, 'a.size()+"/"+a.isEmpty()', init + `a.${method}();`);
  }
  for (const method of [
    "addAll",
    "removeAll",
    "retainAll",
    "containsAll",
    "addAllAbsent"
  ]) {
    check(`${method}(${collection})`, `a.${method}(b)+"/"+a.toString()`, init + extra);
  }
  check(`addAll(int,${collection})`, 'a.addAll(2,b)+"/"+a.toString()', init + extra);
  check(`add(int,${obj})`, "a.toString()", init + 'a.add(1,"fig");');
  check(`set(int,${obj})`, 'a.set(2,"fig")+"/"+a.toString()');
  check("remove(int)", 'a.remove(1)+"/"+a.toString()');
  check("removeElementAt(int)", "a.toString()", init + "a.removeElementAt(1);");
  check("setSize(int)", "a.toString()", init + "a.setSize(2);a.setSize(4);");
  for (const method of ["setElementAt", "insertElementAt"]) {
    check(`${method}(${obj},int)`, "a.toString()", init + `a.${method}("fig",1);`);
  }
  check("iterator()", "a.iterator().next()");
  check("descendingIterator()", "a.descendingIterator().next()");
  check("elements()", "a.elements().nextElement()");
  check("listIterator()", "a.listIterator().next()");
  check("listIterator(int)", "a.listIterator(2).previous()");
  check(
    "clone()",
    'copy.toString()+"/"+a.toString()',
    init + "var copy=a.clone();a.clear();"
  );
  check(`equals(${obj})`, 'a.equals(b)+"/"+a.equals(a)', init + extra);
  check(
    "toArray()",
    'v.length+"/"+v[1]+"/"+v[3]',
    init + "var v=a.toArray();a.clear();"
  );
  check(
    `toArray(${obj}[])`,
    '(v==dst)+"/"+v[1]+"/"+v[4]',
    init + 'String[] dst=new String[]{"a","b","c","d","e"}; var v=a.toArray(dst);'
  );
  check(
    `copyInto(${obj}[])`,
    'dst[1]+"/"+dst[3]',
    init + "String[] dst=new String[4];a.copyInto(dst);"
  );
  for (const part of [true, false]) {
    check(
      `drainTo(${collection}${part ? ",int" : ""})`,
      `a.drainTo(b${part ? ",2" : ""})+"/"+a.toString()+"/"+b.toString()`,
      init + extra
    );
  }
}
