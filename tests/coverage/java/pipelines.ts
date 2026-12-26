import fs from "node:fs";
import type { Case } from "./cases.ts";

export const pipelines: Case[] = [];
const inventory = new Set<string>(
  JSON.parse(
    fs.readFileSync(new URL("./inventory.json", import.meta.url), "utf8")
  ).features.map((f: { name: string }) => f.name)
);
const pkg = "java.util.stream.",
  fn = "java.util.function.";
for (const kind of ["Int", "Long", "Double", ""]) {
  const owner = pkg + kind + "Stream",
    opt = "java.util.Optional" + kind,
    type = kind ? kind.toLowerCase() : "java.lang.Object",
    get = kind ? "getAs" + kind : "get",
    source = owner + ".of(4,2,4,9)",
    pred = fn + kind + "Predicate",
    operator = fn + kind + "UnaryOperator",
    consumer = fn + kind + "Consumer",
    binary = fn + kind + "BinaryOperator",
    fun = fn + kind + "Function";
  function add(sig: string, expr: string, setup = "", cls = owner) {
    const api = cls + "." + sig;
    if (
      inventory.has(api) &&
      !["java.util.Optional.isPresent()", "java.util.Optional.orElseThrow()"].includes(
        api
      )
    ) {
      pipelines.push({
        api,
        id: "pipeline-" + api,
        section: "",
        batch: true,
        setup,
        expression: expr
      });
    }
  }
  function probe(sig: string, expr: string) {
    add(sig, source + "." + expr);
  }
  add("empty()", owner + ".empty().count()");
  add(`of(${type})`, owner + `.of(17).findFirst().${get}()`);
  add(`of(${type}[])`, source + ".count()");
  add("ofNullable(java.lang.Object)", owner + ".ofNullable(null).count()");
  add(
    `concat(${owner},${owner})`,
    `${owner}.concat(${source},${owner}.of(7)).skip(4).findFirst().${get}()`
  );
  for (const m of ["range", "rangeClosed"]) {
    add(`${m}(${type},${type})`, `${owner}.${m}(-2,5).sum()`);
  }
  add(
    `generate(${fn + kind}Supplier)`,
    'n[0]+"/"+count',
    `int[] n=new int[]{0};var count=${owner}.generate(()->(n[0]=n[0]+1)).limit(3).count();`
  );
  add(
    `iterate(${type},${operator})`,
    `${owner}.iterate(1,x->x+2).skip(3).findFirst().${get}()`
  );
  add(
    `iterate(${type},${pred},${operator})`,
    `${owner}.iterate(1,x->x<12,x->x+3).count()`
  );
  for (const [method, exp] of Object.entries({
    count: "count()",
    sum: "sum()+0.25",
    average: "average().getAsDouble()",
    distinct: "distinct().count()",
    sorted: `sorted().findFirst().${get}()`,
    findFirst: `findFirst().${get}()`,
    findAny: `findAny().${get}()`,
    min: `min().${get}()`,
    max: `max().${get}()`,
    toArray: "toArray()[1]",
    iterator: "iterator().next()",
    boxed: "boxed().findFirst().get()",
    summaryStatistics: "summaryStatistics().getMax()",
    asLongStream: "asLongStream().sum()",
    asDoubleStream: "asDoubleStream().sum()+0.5",
    toList: "toList().get(1)"
  })) {
    probe(method + "()", exp);
  }
  probe("limit(long)", "limit(2).count()");
  probe("skip(long)", `skip(2).findFirst().${get}()`);
  for (const m of ["anyMatch", "allMatch", "noneMatch"]) {
    add(
      `${m}(${pred})`,
      'matched+"/"+n[0]',
      `int[] n=new int[]{0};boolean matched=${source}.peek(x->{n[0]=n[0]+1;}).${m}(x->x==2);`
    );
  }
  for (const m of ["takeWhile", "dropWhile", "filter"]) {
    probe(`${m}(${pred})`, `${m}(x->x<5).count()`);
  }
  probe(`map(${kind ? operator : fun})`, `map(x->x*3).findFirst().${get}()`);
  probe(`flatMap(${fun})`, `flatMap(x->${owner}.of(x,x+2)).count()`);
  for (const dest of ["Int", "Long", "Double"]) {
    const target = pkg + dest + "Stream";
    const value =
      dest === "Double"
        ? "x+0.5"
        : kind === "Double"
          ? "(int)x+1"
          : kind === "Long" && dest === "Int"
            ? "(int)x+1"
            : "x+1";
    probe(
      `mapTo${dest}(${fn + kind}To${dest}Function)`,
      `mapTo${dest}(x->${value}).sum()+0.5`
    );
    probe(
      `flatMapTo${dest}(${fun})`,
      `flatMapTo${dest}(x->${target}.of(x,x+1)).sum()+0.5`
    );
  }
  probe(`mapToObj(${fun})`, "mapToObj(x->x+2).findFirst().get()");
  probe(`reduce(${type},${binary})`, "reduce(3,(x,y)->x+y)");
  probe(`reduce(${binary})`, `reduce((x,y)->x+y).${get}()`);
  for (const m of ["forEach", "forEachOrdered", "peek"]) {
    add(
      `${m}(${consumer})`,
      "v[0]",
      `int[] v=new int[]{0};${source}.${m}(x->{v[0]=v[0]*10+(int)x;})${m === "peek" ? ".filter(x->x>0).count()" : ""};`
    );
  }
  const builder = `var b=${owner}.builder();b.add(3).add(4);`;
  add("builder()", "b.build().count()", builder);
  add(`add(${type})`, "b.build().count()", builder, owner + ".Builder");
  add(
    `accept(${type})`,
    "b.build().count()",
    builder + "b.accept(5);",
    owner + ".Builder"
  );
  add("build()", "b.build().count()", builder, owner + ".Builder");
  const val = kind === "Double" ? "4.5" : kind ? "7" : '"xy"',
    full = opt + `.of(${val})`,
    empty = opt + ".empty()";
  for (const [sig, expression] of Object.entries({
    "empty()": empty + ".isEmpty()",
    [`of(${type})`]: full + ".isPresent()",
    "ofNullable(java.lang.Object)": opt + ".ofNullable(null).isPresent()",
    "isEmpty()": full + ".isEmpty()",
    "isPresent()": empty + ".isPresent()",
    [get + "()"]: full + "." + get + "()",
    "equals(java.lang.Object)": full + `.equals(${full})`,
    "orElseThrow()": full + ".orElseThrow()",
    [`orElse(${type})`]: empty + `.orElse(${val})`,
    [`orElseGet(${fn + kind}Supplier)`]: empty + `.orElseGet(()->${val})`,
    "stream()": full + ".stream().count()",
    "toString()": full + ".toString()"
  })) {
    add(sig, expression, "", opt);
  }
  for (const m of ["ifPresent", "ifPresentOrElse"]) {
    add(
      `${m}(${consumer}${m === "ifPresent" ? "" : ",java.lang.Runnable"})`,
      "a[0]",
      `int[] a=new int[]{2};${m === "ifPresent" ? full : empty}.${m}(x->{a[0]=9;}${m === "ifPresent" ? "" : ",()->{a[0]=4;}"});`,
      opt
    );
  }
  if (!kind) {
    add(`filter(${pred})`, opt + ".of(3).filter(x->x>4).isEmpty()", "", opt);
    add(`map(${fun})`, opt + ".of(3).map(x->x*5).get()", "", opt);
    add(`flatMap(${fun})`, `${opt}.of(3).flatMap(x->${opt}.of(x+8)).get()`, "", opt);
    add(`or(${fn}Supplier)`, `${opt}.empty().or(()->${full}).get()`, "", opt);
  }
  if (kind) {
    const stats = "java.util." + kind + "SummaryStatistics";
    const init = `var a=new ${stats}();a.accept(9);a.accept(-4);a.accept(6);`;
    add(kind + "SummaryStatistics()", "a.getCount()", init, stats);
    add(
      `${kind}SummaryStatistics(long,${type},${type},${kind === "Double" ? "double" : "long"})`,
      `new ${stats}(3,-2,7,11).getAverage()`,
      "",
      stats
    );
    for (const m of ["getSum", "getAverage", "getCount", "getMax", "getMin"]) {
      add(m + "()", `a.${m}()+0.25`, init, stats);
    }
    add(`accept(${type})`, "a.getSum()+0.25", init, stats);
    add(
      `combine(${stats})`,
      "a.getSum()+0.25",
      init + `var b=new ${stats}();b.accept(-9);a.combine(b);`,
      stats
    );
  }
}
