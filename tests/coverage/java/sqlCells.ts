import type { Case } from "./cases.ts";

export const sqlCells: Case[] = [];
const base = "javax.sql.rowset.BaseRowSet",
  row = "javax.sql.RowSet",
  rs = "java.sql.ResultSet",
  fresh = `var r=javax.sql.rowset.RowSetProvider.newFactory().createCachedRowSet();`,
  str = "java.lang.String";

function check(owner: string, sig: string, body: string, expr: string) {
  const api = owner + "." + sig;
  sqlCells.push({
    api,
    id: "sql-cell-" + api,
    section: "",
    batch: true,
    setup: `String out="";try{${fresh}${body}out=""+(${expr});}catch(Exception ex){throw new RuntimeException("SQL cell failed");}`,
    expression: "out"
  });
}

for (const [kind, t, val, code] of [
  ["Date", "java.sql.Date", "new java.sql.Date(175600000L)", 91],
  ["Time", "java.sql.Time", "new java.sql.Time(45000000L)", 92],
  ["Timestamp", "java.sql.Timestamp", "new java.sql.Timestamp(-1234L)", 93],
  ["BigDecimal", "java.math.BigDecimal", 'new java.math.BigDecimal("125.250")', 3]
] as const) {
  for (const [key, kt] of [
    ["1", "int"],
    ['"cell"', str]
  ]) {
    const m = `var m=new javax.sql.rowset.RowSetMetaDataImpl();m.setColumnCount(1);m.setColumnName(1,"cell");m.setColumnType(1,${code});r.setMetaData(m);${rs} a=r;a.moveToInsertRow();`,
      save = `a.insertRow();a.moveToCurrentRow();a.first();`,
      read = `a.get${kind}(${key}).${kind === "BigDecimal" ? "toPlainString" : "getTime"}()`;
    check(
      rs,
      `update${kind}(${kt},${t})`,
      m + `a.update${kind}(${key},${val});` + save,
      read
    );
    check(
      rs,
      `get${kind}(${kt})`,
      m + `a.update${kind}(1,${val});` + save,
      read + '+"/"+a.wasNull()'
    );
    for (const owner of [base, row]) {
      for (const cal of kind === "BigDecimal" ? [false] : [true, false]) {
        const pre = `${base} b=(${base})r;${owner} a=${owner === row ? "r" : "b"};var value=${val};`,
          call = `a.set${kind}(${key},value${cal ? ",java.util.Calendar.getInstance()" : ""});`,
          named = kt === str;
        check(
          owner,
          `set${kind}(${kt},${t}${cal ? ",java.util.Calendar" : ""})`,
          pre +
            (named
              ? `boolean rejected=false;try{${call}}catch(java.sql.SQLFeatureNotSupportedException e){rejected=true;}`
              : call),
          named
            ? 'rejected+"/"+b.getParams().length'
            : cal
              ? 'b.getParams().length+"/"+(b.getParams()[0]!=null)'
              : "b.getParams()[0]==value"
        );
      }
    }
  }
}
for (const owner of [base, row]) {
  for (const k of ["RowId", "SQLXML", "URL"]) {
    for (const [key, kt] of [
      ["1", "int"],
      ['"cell"', str]
    ]) {
      if (k === "URL" && kt === str) {
        continue;
      }
      const type = k === "URL" ? "java.net.URL" : "java.sql." + k;
      check(
        owner,
        `set${k}(${kt},${type})`,
        `${base} b=(${base})r;${owner} a=${owner === row ? "r" : "b"};boolean rejected=false;try{a.set${k}(${key},null);}catch(java.sql.SQLFeatureNotSupportedException e){rejected=true;}`,
        'rejected+"/"+b.getParams().length'
      );
    }
  }
}
