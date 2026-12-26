import type { Case } from "./cases.ts";

export const rowBindings: Case[] = [];
const base = "javax.sql.rowset.BaseRowSet",
  rs = "java.sql.ResultSet",
  row = "javax.sql.RowSet",
  str = "java.lang.String",
  obj = "java.lang.Object",
  reader = "java.io.Reader",
  stream = "java.io.InputStream",
  serial = "javax.sql.rowset.serial.",
  bytes = "new byte[]{65,66,67,68}",
  binary = `new java.io.ByteArrayInputStream(${bytes})`,
  text = 'new java.io.StringReader("abcd")';
const fresh = `var r=javax.sql.rowset.RowSetProvider.newFactory().createCachedRowSet();`,
  bind = `${fresh}${base} b=(${base})r;`;

function check(type: string, sig: string, setup: string, expr: string) {
  const api = type + "." + sig;
  rowBindings.push({
    api,
    id: "row-binding-" + api,
    section: "",
    batch: true,
    setup: `String out="";try{${setup}out=""+(${expr});}catch(Exception ex){throw new RuntimeException("row binding failed");}`,
    expression: "out"
  });
}

const entries = [
  ["Int", "int", "5"],
  ["Boolean", "boolean", "true"],
  ["Byte", "byte", "(byte)8"],
  ["Short", "short", "(short)9"],
  ["Long", "long", "41"],
  ["String", str, '"bound"'],
  ["Object", obj, '"object"'],
  ["Float", "float", "2.5f"],
  ["Double", "double", "3.25"],
  ["Bytes", "byte[]", bytes],
  ["NString", str, '"é"'],
  ["Null", "int", "4"],
  ["Null", "int," + str, '12,"varchar"'],
  ["Object", obj + ",int", '"name",12'],
  ["Object", obj + ",int,int", '"name",12,2'],
  ["Blob", "java.sql.Blob", `new ${serial}SerialBlob(${bytes})`],
  ["Clob", "java.sql.Clob", `new ${serial}SerialClob(new char[]{'a','b'})`]
];
for (const name of [
  "AsciiStream",
  "BinaryStream",
  "CharacterStream",
  "Blob",
  "Clob",
  "NClob",
  "NCharacterStream"
]) {
  const chars = ["Clob", "NClob", "CharacterStream", "NCharacterStream"].includes(name);
  for (const len of [false, true]) {
    entries.push([
      name,
      (chars ? reader : stream) +
        (len ? (name.startsWith("N") || name.endsWith("lob") ? ",long" : ",int") : ""),
      (chars ? text : binary) + (len ? ",3" : "")
    ]);
  }
}
for (const owner of [base, row]) {
  const setup = bind + `${owner} a=${owner === base ? "b" : "r"};a.setInt(1,17);`;
  for (const [name, types, values] of entries) {
    for (const named of [false, true]) {
      if (
        !named &&
        ["Int", "Boolean", "Byte", "Short", "Long", "String", "Object"].includes(
          name
        ) &&
        !types.includes(",")
      ) {
        continue;
      }
      const method = "set" + name,
        sig = `${method}(${named ? str : "int"},${types})`,
        call = `a.${method}(${named ? '"key"' : 2},${values});`,
        unsupported =
          named ||
          name === "Clob" ||
          name === "NString" ||
          name === "NClob" ||
          name === "NCharacterStream" ||
          (types.startsWith("java.io.") &&
            (!types.includes(",") || name.endsWith("lob")));
      if (name === "Clob" && !named && types === "java.sql.Clob") {
        check(
          owner,
          sig,
          setup +
            `boolean rejected=false;try{${call}}catch(java.sql.SQLException e){rejected=true;}`,
          'rejected+"/"+b.getParams().length'
        );
      } else if (unsupported) {
        check(
          owner,
          sig,
          setup +
            `boolean rejected=false;try{${call}}catch(java.sql.SQLFeatureNotSupportedException e){rejected=true;}`,
          'rejected+"/"+b.getParams().length+"/"+b.getParams()[0]'
        );
      } else {
        check(
          owner,
          sig,
          setup + call,
          name === "Float" || name === "Double"
            ? "b.getParams()[1]"
            : 'b.getParams().length+"/"+b.getParams()[0]+"/"+(b.getParams()[1]!=null)'
        );
      }
    }
  }
  check(owner, "getTypeMap()", setup, "a.getTypeMap()==null");
  check(
    owner,
    "setTypeMap(java.util.Map)",
    setup + "a.setTypeMap(null);",
    "a.getTypeMap()==null"
  );
}
check(
  base,
  `setUnicodeStream(int,${stream},int)`,
  bind + `b.setUnicodeStream(1,${binary},3);`,
  "b.getParams().length"
);
for (const [suffix, typ, value, out, sqltype] of [
  ["Boolean", "boolean", "true", "a.getBoolean(K)", 16],
  ["Float", "float", "2.75f", "a.getFloat(K)", 6],
  ["Double", "double", "4.5", "a.getDouble(K)", 8],
  ["Bytes", "byte[]", bytes, "a.getBytes(K)[2]", -3]
] as const) {
  const init =
    fresh +
    `var m=new javax.sql.rowset.RowSetMetaDataImpl();m.setColumnCount(1);m.setColumnName(1,"cell");m.setColumnType(1,${sqltype});r.setMetaData(m);${rs} a=r;a.moveToInsertRow();`;
  for (const [key, t] of [
    ["1", "int"],
    ['"cell"', str]
  ]) {
    const read = out.replace("K", key);
    check(
      rs,
      `update${suffix}(${t},${typ})`,
      init +
        `a.update${suffix}(${key},${value});a.insertRow();a.moveToCurrentRow();a.first();`,
      read
    );
    check(
      rs,
      `get${suffix}(${t})`,
      init +
        `a.update${suffix}(1,${value});a.insertRow();a.moveToCurrentRow();a.first();`,
      read + '+"/"+a.wasNull()'
    );
  }
}
const cache = "javax.sql.rowset.CachedRowSet",
  init = (t: number) =>
    fresh +
    `var m=new javax.sql.rowset.RowSetMetaDataImpl();m.setColumnCount(1);m.setColumnName(1,"data");m.setColumnType(1,${t});r.setMetaData(m);${rs} a=r;a.moveToInsertRow();`,
  save = "a.insertRow();a.moveToCurrentRow();a.first();",
  ready = init(12) + 'a.updateString(1,"abc");' + save;
for (const [key, k] of [
  ["1", "int"],
  ['"data"', str]
]) {
  for (const [suffix, val, typ] of [
    ["Blob", `new ${serial}SerialBlob(${bytes})`, 2004],
    ["Clob", `new ${serial}SerialClob(new char[]{'a','b'})`, 2005]
  ] as const) {
    const prefix = init(typ) + `a.updateObject(1,${val});` + save;
    check(rs, `get${suffix}(${k})`, prefix, `a.get${suffix}(${key}).length()`);
    check(
      rs,
      `update${suffix}(${k},java.sql.${suffix})`,
      prefix +
        `boolean rejected=false;try{a.update${suffix}(${key},${val});}catch(java.sql.SQLException e){rejected=true;}`,
      'rejected+"/"+a.rowUpdated()'
    );
  }
  check(
    rs,
    `updateObject(${k},${obj},int)`,
    ready + `a.updateObject(${key},"new",2);`,
    "a.getString(1)"
  );
  for (const [op, input, t] of [
    ["AsciiStream", binary, stream],
    ["BinaryStream", binary, stream],
    ["CharacterStream", text, reader],
    ["NCharacterStream", text, reader],
    ["Blob", binary, stream],
    ["Clob", text, reader],
    ["NClob", text, reader]
  ]) {
    check(
      rs,
      `update${op}(${k},${t})`,
      ready +
        `boolean rejected=false;try{a.update${op}(${key},${input});}catch(java.sql.SQLFeatureNotSupportedException ex){rejected=true;}`,
      'rejected+"/"+a.getString(1)'
    );
  }
  for (const op of ["NString", "NCharacterStream", "SQLXML", "RowId", "NClob"]) {
    check(
      rs,
      `get${op}(${k})`,
      ready +
        `boolean rejected=false;try{a.get${op}(${key});}catch(java.sql.SQLFeatureNotSupportedException ex){rejected=true;}`,
      'rejected+"/"+a.getString(1)'
    );
  }
  check(
    rs,
    `updateNString(${k},${str})`,
    ready +
      `boolean rejected=false;try{a.updateNString(${key},"def");}catch(java.sql.SQLFeatureNotSupportedException ex){rejected=true;}`,
    'rejected+"/"+a.getString(1)'
  );
}
check(rs, "close()", ready + "a.close();", "r.size()");
check(rs, "getWarnings()", ready, "a.getWarnings()==null");
check(rs, "clearWarnings()", ready + "a.clearWarnings();", "a.getWarnings()==null");
check(rs, "getStatement()", ready, "a.getStatement()==null");
check(cache, "getRowSetWarnings()", ready, "r.getRowSetWarnings()==null");
check(cache, "setOriginalRow()", ready + "r.setOriginalRow();", "r.rowInserted()");
check(cache, "undoInsert()", ready + "r.undoInsert();", "r.size()");
check(cache, "restoreOriginal()", ready + "r.restoreOriginal();", "r.size()");
check(
  cache,
  "undoDelete()",
  ready + "r.setOriginalRow();r.setShowDeleted(true);r.deleteRow();r.undoDelete();",
  "r.rowDeleted()"
);
for (const fn of ["cancelRowUpdates", "refreshRow"]) {
  check(
    rs,
    `${fn}()`,
    ready + `r.setOriginalRow();a.updateString(1,"edited");a.updateRow();a.${fn}();`,
    'a.getString(1)+"/"+a.rowUpdated()'
  );
}
