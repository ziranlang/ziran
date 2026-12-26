import fs from "node:fs";
import type { Case } from "./cases.ts";

export const rows: Case[] = [];
const inventory = new Set<string>(
  JSON.parse(
    fs.readFileSync(new URL("./inventory.json", import.meta.url), "utf8")
  ).features.map((f: { name: string }) => f.name)
);
const pkg = "javax.sql.rowset.",
  meta = pkg + "RowSetMetaDataImpl",
  factory = pkg + "RowSetProvider.newFactory()",
  fresh = `var r=${factory}.createCachedRowSet();`;
let setup = "";

function check(type: string, sig: string, expression: string, steps = "") {
  const api = type + "." + sig;
  if (inventory.has(api)) {
    rows.push({
      id: "rows-" + api,
      api,
      section: "",
      batch: true,
      setup: `String result="";try{${setup}${steps}result=""+(${expression});}catch(Exception ex){throw new RuntimeException("row operation failed");}`,
      expression: "result"
    });
  }
}

const columns: Record<string, [string, string]> = {
  AutoIncrement: ["boolean", "true"],
  CaseSensitive: ["boolean", "true"],
  Currency: ["boolean", "true"],
  Searchable: ["boolean", "true"],
  Signed: ["boolean", "true"],
  CatalogName: ["java.lang.String", '"shop"'],
  ColumnName: ["java.lang.String", '"sku"'],
  ColumnLabel: ["java.lang.String", '"Item"'],
  ColumnTypeName: ["java.lang.String", '"INTEGER"'],
  SchemaName: ["java.lang.String", '"west"'],
  TableName: ["java.lang.String", '"goods"'],
  ColumnDisplaySize: ["int", "23"],
  ColumnType: ["int", "4"],
  Precision: ["int", "12"],
  Scale: ["int", "3"],
  Nullable: ["int", "1"]
};
for (const owner of [meta, "javax.sql.RowSetMetaData", "java.sql.ResultSetMetaData"]) {
  setup = `var m=new ${meta}();m.setColumnCount(2);${owner} a=m;`;
  check(owner, "RowSetMetaDataImpl()", "a.getColumnCount()");
  check(owner, "setColumnCount(int)", "a.getColumnCount()", "a.setColumnCount(3);");
  check(owner, "getColumnCount()", "a.getColumnCount()");
  for (const [name, [type, v]] of Object.entries(columns)) {
    const get = (type === "boolean" || name === "Nullable" ? "is" : "get") + name;
    check(owner, `set${name}(int,${type})`, `a.${get}(2)`, `a.set${name}(2,${v});`);
    check(owner, get + "(int)", `a.${get}(2)`, `m.set${name}(2,${v});`);
  }
  for (const method of [
    "isReadOnly",
    "isWritable",
    "isDefinitelyWritable",
    "getColumnClassName"
  ]) {
    check(owner, method + "(int)", `a.${method}(2)`, "m.setColumnType(2,4);");
  }
}
setup = fresh;
check(pkg + "RowSetProvider", "newFactory()", "r.size()");
check(pkg + "RowSetFactory", "createCachedRowSet()", "r.size()");
const props: Record<string, [string, string]> = {
  Command: ["java.lang.String", '"select value from items"'],
  Username: ["java.lang.String", '"reader"'],
  Password: ["java.lang.String", '"local"'],
  DataSourceName: ["java.lang.String", '"localRows"'],
  Url: ["java.lang.String", '"jdbc:local:items"'],
  EscapeProcessing: ["boolean", "false"],
  ReadOnly: ["boolean", "false"],
  ShowDeleted: ["boolean", "true"],
  MaxRows: ["int", "42"],
  MaxFieldSize: ["int", "72"],
  QueryTimeout: ["int", "17"],
  Type: ["int", "1005"],
  Concurrency: ["int", "1007"],
  TransactionIsolation: ["int", "8"],
  FetchDirection: ["int", "1001"],
  FetchSize: ["int", "12"],
  PageSize: ["int", "8"],
  TableName: ["java.lang.String", '"items"']
};
for (const owner of [
  "javax.sql.RowSet",
  pkg + "BaseRowSet",
  pkg + "CachedRowSet",
  "java.sql.ResultSet"
]) {
  setup =
    fresh +
    `javax.sql.rowset.BaseRowSet b=(javax.sql.rowset.BaseRowSet)r;${owner} a=${owner === pkg + "BaseRowSet" ? "b" : "r"};`;
  for (const [name, [type, v]] of Object.entries(props)) {
    const get = (name === "ReadOnly" ? "is" : "get") + name + "()";
    check(owner, `set${name}(${type})`, "a." + get, `a.set${name}(${v});`);
    check(owner, get, "a." + get, `r.set${name}(${v});`);
  }
  check(owner, "getParams()", "a.getParams()[0]", "a.setInt(1,47);");
  check(
    owner,
    "clearParameters()",
    "b.getParams().length",
    "a.setInt(1,47);a.clearParameters();"
  );
  for (const [name, type, value] of [
    ["Int", "int", "47"],
    ["Short", "short", "(short)18"],
    ["Long", "long", "75"],
    ["Byte", "byte", "(byte)7"],
    ["Boolean", "boolean", "true"],
    ["String", "java.lang.String", '"abc"'],
    ["Object", "java.lang.Object", '"val"']
  ]) {
    check(
      owner,
      `set${name}(int,${type})`,
      "b.getParams()[0]",
      `a.set${name}(1,${value});`
    );
  }
}
const init = `var m=new ${meta}();m.setColumnCount(2);m.setColumnName(1,"id");m.setColumnType(1,4);m.setColumnName(2,"code");m.setColumnType(2,12);${fresh}r.setMetaData(m);`;
const insert = (n: number) =>
  `r.moveToInsertRow();r.updateInt(1,${n});r.updateString(2,"K${n}");r.insertRow();r.moveToCurrentRow();`;
const cached = pkg + "CachedRowSet",
  rs = "java.sql.ResultSet";
setup = init;
check(
  cached,
  "setMetaData(javax.sql.RowSetMetaData)",
  "r.getMetaData().getColumnName(2)"
);
check(
  cached,
  "setKeyColumns(int[])",
  "r.getKeyColumns()[0]",
  "r.setKeyColumns(new int[]{2});"
);
check(
  cached,
  "getKeyColumns()",
  "r.getKeyColumns().length",
  "r.setKeyColumns(new int[]{2,1});"
);
setup +=
  insert(12) + insert(23) + insert(34) + "r.beforeFirst();java.sql.ResultSet a=r;";
check(cached, "size()", "r.size()");
check(cached, "release()", "r.size()", "r.release();");
check(rs, "getMetaData()", "a.getMetaData().getColumnCount()");
check(rs, "findColumn(java.lang.String)", 'a.findColumn("CODE")');
for (const [sig, steps, expr] of [
  [
    "absolute(int)",
    "boolean ok=a.absolute(-2);boolean failed=false;try{a.getInt(1);}catch(Exception bad){failed=true;}a.absolute(2);",
    'ok+"/"+failed+"/"+a.getInt(1)'
  ],
  ["beforeFirst()", "a.last();a.beforeFirst();", "a.isBeforeFirst()"],
  ["afterLast()", "a.afterLast();", "a.isAfterLast()"],
  ["first()", "a.last();a.first();", "a.getInt(1)"],
  ["last()", "a.last();", "a.getInt(1)"],
  ["relative(int)", "a.first();a.relative(2);", "a.getString(2)"],
  ["previous()", "a.afterLast();a.previous();", "a.getInt(1)"],
  ["next()", "a.next();", "a.getInt(1)"],
  ["getRow()", "a.absolute(2);", "a.getRow()"],
  ["isAfterLast()", "a.afterLast();", "a.isAfterLast()"],
  ["isBeforeFirst()", "a.beforeFirst();", "a.isBeforeFirst()"],
  ["isFirst()", "a.next();", "a.isFirst()"],
  ["isLast()", "a.last();", "a.isLast()"],
  [
    "moveToInsertRow()",
    'a.moveToInsertRow();a.updateInt(1,92);a.updateString(2,"z");a.insertRow();a.moveToCurrentRow();',
    "r.size()"
  ],
  ["insertRow()", insert(81), "r.size()"],
  [
    "moveToCurrentRow()",
    "a.first();a.moveToInsertRow();a.moveToCurrentRow();",
    "a.getInt(1)"
  ]
]) {
  check(rs, sig, expr, steps);
}
setup += "a.next();";
for (const [type, key, text] of [
  ["int", "1", "2"],
  ["java.lang.String", '"ID"', '"code"']
]) {
  for (const [name, kind, value] of [
    ["Int", "int", "91"],
    ["Long", "long", "73"],
    ["Short", "short", "(short)14"],
    ["Byte", "byte", "(byte)21"],
    ["String", "java.lang.String", '"test"'],
    ["Object", "java.lang.Object", '"obj"']
  ]) {
    const arg = kind.startsWith("java") ? text : key;
    check(rs, `get${name}(${type})`, `a.get${name}(${arg})`);
    check(
      rs,
      `update${name}(${type},${kind})`,
      `a.get${name}(${arg})`,
      `a.update${name}(${arg},${value});a.updateRow();`
    );
  }
  check(
    rs,
    `updateNull(${type})`,
    "a.wasNull()",
    `a.updateNull(${text});a.updateRow();a.getString(2);`
  );
  check(
    cached,
    `columnUpdated(${type})`,
    `r.columnUpdated(${key})`,
    "r.updateInt(1,99);r.updateRow();"
  );
}
check(rs, "rowInserted()", "a.rowInserted()");
check(rs, "rowUpdated()", "a.rowUpdated()", "a.updateInt(1,51);a.updateRow();");
check(rs, "rowDeleted()", "a.rowDeleted()", "r.setShowDeleted(true);a.deleteRow();");
check(
  rs,
  "updateRow()",
  "a.getInt(1)",
  "a.updateInt(1,51);a.updateRow();a.beforeFirst();a.next();"
);
check(rs, "deleteRow()", "a.getInt(1)", "a.deleteRow();a.beforeFirst();a.next();");
check(rs, "wasNull()", "a.wasNull()", "a.updateNull(2);a.updateRow();a.getString(2);");
