import type { Case } from "./cases.ts";

export const priorities: Case[] = [];
const obj = "java.lang.Object",
  com = "java.util.Comparator",
  col = "java.util.Collection",
  unit = "java.util.concurrent.TimeUnit";
for (const type of [
  "java.util.PriorityQueue",
  "java.util.concurrent.PriorityBlockingQueue"
]) {
  const block = type.includes("Blocking"),
    simple = type.split(".").at(-1),
    make = `new ${type}<String>`,
    empty = `var q=${make}();`,
    fill = 'q.add("zz");q.add("alpha");q.add("red");q.add("blue");',
    pre = empty + fill,
    c = "java.util.Comparator<String> c=(x,y)->x.length()-y.length();",
    list = 'var b=new java.util.ArrayList<String>();b.add("alpha");b.add("blue");';
  function check(sig: string, expr: string, steps = "", start = pre) {
    const api = type + "." + sig;
    priorities.push({
      api,
      id: "priority-" + api,
      batch: true,
      section: "",
      setup: `String out="";try{${start}${steps}out=""+(${expr});}catch(Exception ex){throw new RuntimeException("priority error");}`,
      expression: "out"
    });
  }
  check(simple + "()", 'q.peek()+"/"+q.size()');
  check(simple + "(int)", 'q.poll()+"/"+q.poll()', fill, `var q=${make}(1);`);
  check(
    simple + `(int,${com})`,
    'q.poll()+"/"+q.poll()',
    fill,
    c + `var q=${make}(2,c);`
  );
  check(
    simple + `(${col})`,
    `q.poll()+"/"+q.poll()`,
    `b.add("a");var q=${make}(b);`,
    list
  );
  check(`add(${obj})`, 'q.add("abc")+"/"+q.peek()');
  check("size()", "q.size()", 'q.add("red");');
  check("clear()", "q.isEmpty()", "q.clear();");
  check("comparator()", "q.comparator()==c", "", c + `var q=${make}(3,c);`);
  check(`contains(${obj})`, 'q.contains("blue") && !q.contains("orange")');
  check("iterator()", "q.iterator().next()");
  check(
    "spliterator()",
    'q.spliterator().characteristics()+"/"+q.spliterator().estimateSize()'
  );
  check(`offer(${obj})`, 'q.offer("a")+"/"+q.poll()');
  check("peek()", 'q.peek()+"/"+q.size()');
  check("poll()", 'q.poll()+"/"+q.poll()+"/"+q.poll()+"/"+q.poll()');
  check(`remove(${obj})`, 'q.remove("alpha")+"/"+q.peek()');
  check("toArray()", "q.toArray()[1]");
  check(`toArray(${obj}[])`, "q.toArray(new String[0])[2]");
  for (const fn of ["removeAll", "retainAll"]) {
    check(fn + `(${col})`, `q.${fn}(b)+"/"+q.poll()+"/"+q.poll()`, list);
  }
  check(
    "forEach(java.util.function.Consumer)",
    "seen[0]",
    "int[] seen=new int[]{0};java.util.function.Consumer<String> f=x->{seen[0]+=x.length();};q.forEach(f);"
  );
  check(
    "removeIf(java.util.function.Predicate)",
    'q.removeIf(p)+"/"+q.poll()+"/"+q.size()',
    "java.util.function.Predicate<String> p=x->x.length()>3;"
  );
  if (!block) {
    check(simple + `(${com})`, "q.poll()", fill, c + `var q=${make}(c);`);
    check(simple + `(${type})`, `${make}(q).poll()`);
    check(
      simple + "(java.util.SortedSet)",
      `${make}(s).poll()`,
      's.add("z");s.add("a");',
      "var s=new java.util.TreeSet<String>();"
    );
  } else {
    check("toString()", "q.toString()");
    check("take()", 'q.take()+"/"+q.size()');
    check(`put(${obj})`, "q.peek()", 'q.put("aaa");');
    check(`poll(long,${unit})`, `q.poll(1,${unit}.SECONDS)`);
    check(`offer(${obj},long,${unit})`, `q.offer("a",1,${unit}.SECONDS)+"/"+q.peek()`);
    check("remainingCapacity()", "q.remainingCapacity()");
    for (const count of [false, true]) {
      check(
        `drainTo(${col}${count ? ",int" : ""})`,
        `q.drainTo(b${count ? ",2" : ""})+"/"+b.toString()+"/"+q.size()`,
        "var b=new java.util.ArrayList<String>();"
      );
    }
  }
}
