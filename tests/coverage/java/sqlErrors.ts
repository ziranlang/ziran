import fs from "node:fs";
import type { Case } from "./cases.ts";

export const sqlErrors: Case[] = [];
const pkg = "java.sql.";

function add(api: string, setup: string, expression: string) {
  sqlErrors.push({
    api,
    id: "sql-errors-" + api,
    batch: true,
    section: "",
    setup,
    expression
  });
}

const inspect =
  'e.toString()+"/"+e.getSQLState()+"/"+e.getErrorCode()+"/"+(e.getCause()==cause)';
for (const { name: api } of JSON.parse(
  fs.readFileSync(new URL("./inventory.json", import.meta.url), "utf8")
).features as { name: string }[]) {
  const m =
    /^java\.sql\.(SQL\w*Exception|SQLWarning|DataTruncation|BatchUpdateException)\.\1\((.*)\)$/.exec(
      api
    );
  if (!m || m[2].includes("long[]")) {
    continue;
  }
  const type = m[1];
  let strings = 0,
    ints = 0,
    bools = 0;
  const args =
    m[2] === ""
      ? []
      : m[2].split(",").map((t) => {
          switch (t) {
            case "java.lang.String":
              return strings++ ? '"42001"' : '"invalid data"';
            case "java.lang.Throwable":
              return "cause";
            case "int":
              return type === "DataTruncation" ? ["3", "44", "27"][ints++] : "57";
            case "boolean":
              return bools++ ? "false" : "true";
            case "int[]":
              return "counts";
            case "java.util.Map":
              return "null";
            default:
              throw Error(api);
          }
        });
  const batch = args.includes("counts");
  const setup = `var cause=new java.lang.IllegalArgumentException("data");${batch ? "int[] counts=new int[]{7,-2,9};" : ""}var e=new ${pkg + type}(${args.join(",")});${batch ? "counts[0]=70;" : ""}`;
  add(api, setup, inspect + (batch ? '+"/"+e.getUpdateCounts()[0]' : ""));
}
for (const kind of ["Exception", "Warning"]) {
  const owner = pkg + "SQL" + kind;
  const init = `var a=new ${owner}("a","test",-23);var b=new ${owner}("b");var c=new ${owner}("c");`;
  const chain = init + `a.setNext${kind}(b);a.setNext${kind}(c);`;
  add(owner + `.getNext${kind}()`, chain, `a.getNext${kind}()==b`);
  add(owner + `.setNext${kind}(${owner})`, chain, `b.getNext${kind}()==c`);
  if (kind === "Exception") {
    for (const get of ["getErrorCode", "getSQLState"]) {
      add(owner + "." + get + "()", init, `a.${get}()`);
    }
    add(
      owner + ".iterator()",
      chain + "var it=a.iterator();",
      "it.next()==a&&it.next()==b&&it.next()==c&&!it.hasNext()"
    );
  }
}
for (const get of ["getUpdateCounts", "getLargeUpdateCounts"]) {
  add(
    pkg + "BatchUpdateException." + get + "()",
    `var e=new java.sql.BatchUpdateException(new int[]{4,-3});var v=e.${get}();v[1]=3;`,
    `e.${get}()[1]`
  );
}
for (const get of [
  "getIndex",
  "getParameter",
  "getRead",
  "getDataSize",
  "getTransferSize"
]) {
  add(
    pkg + "DataTruncation." + get + "()",
    "var e=new java.sql.DataTruncation(5,false,true,12,9);",
    `e.${get}()`
  );
}
add(
  pkg + "SQLClientInfoException.getFailedProperties()",
  "var e=new java.sql.SQLClientInfoException();",
  "e.getFailedProperties()==null"
);
