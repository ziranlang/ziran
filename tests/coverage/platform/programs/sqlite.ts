// SQLite module coverage: durable tables, typed values, parameter binding,
// imported read-only snapshots and the documented error workflows.

import { open, openReadOnly } from "../../../../modules/sqlite/sqlite";
import { workspace } from "../../../../modules/files/workspace";
import { check, until } from "./harness.ts";

/** A minimal valid empty SQLite database: one 4 KiB page whose schema
 * b-tree holds zero rows. Python sqlite3 verifies it as `ok`. */
function emptySnapshot(): number[] {
  const page: number[] = new Array(4096).fill(0);
  const magic = "SQLite format 3\u0000";

  for (let i = 0; i < magic.length; i += 1) {
    page[i] = magic.charCodeAt(i);
  }

  page[16] = 0x10;
  page[17] = 0x00;
  page[18] = 1;
  page[19] = 1;
  page[21] = 64;
  page[22] = 32;
  page[23] = 32;
  page[28] = 0;
  page[29] = 0;
  page[30] = 0;
  page[31] = 1;
  page[44] = 0;
  page[45] = 0;
  page[46] = 0;
  page[47] = 1;
  page[56] = 0;
  page[57] = 0;
  page[58] = 0;
  page[59] = 1;
  page[100] = 0x0d;
  page[105] = 0x10;
  page[106] = 0x00;

  return page;
}

export async function run(): Promise<void> {
  const db = open("platform-parity");
  check(
    "sqlite-open-ready",
    await until(() => db.ready(), 100000),
    "opened database reports ready"
  );

  db.exec("drop table if exists t");
  db.exec("create table t (k text primary key, n integer, r real, tag text)");
  const count = db.query("select count(*) as c from t", []);
  check(
    "sqlite-create-table",
    count.length === 1 && count[0].c === 0,
    "created table starts with zero rows"
  );

  const first = db.run("insert into t values (?, ?, ?, ?)", ["a", 7, 2.5, "x"]);
  const second = db.run("insert into t values (?, ?, ?, ?)", ["b", null, null, null]);
  check(
    "sqlite-run-changes",
    first === 1 && second === 1,
    "parameter inserts report one change each"
  );

  const rows = db.query("select k, n, r, tag from t order by k", []);
  const a = rows[0];
  const b = rows[1];
  check(
    "sqlite-query-values",
    rows.length === 2 &&
      a.k === "a" &&
      a.n === 7 &&
      a.r !== null &&
      (a.r as number) - 2.5 < 1e-9 &&
      a.tag === "x" &&
      b.k === "b" &&
      b.n === null &&
      b.r === null &&
      b.tag === null,
    "query returns stored text, integer, real and null values"
  );

  let badSql = "";

  try {
    db.exec("this is not sql");
  } catch (error) {
    badSql = String(error);
  }

  check(
    "sqlite-error-bad-sql",
    badSql.includes("sqlite.exec:"),
    "invalid SQL raises an sqlite.exec error"
  );

  db.close();
  let closedError = "";

  try {
    db.query("select 1", []);
  } catch (error) {
    closedError = String(error);
  }

  check(
    "sqlite-closed-error",
    closedError.includes("sqlite.query:") && closedError.includes("closed"),
    "closed database rejects queries with a closed error"
  );

  const store = workspace("platform-sqlite");
  const writer = store.create("snapshot.db", 65536);
  writer.write(emptySnapshot());
  writer.finish();
  const ro = openReadOnly(store.root(), "snapshot.db");
  const ready = await until(() => ro.ready(), 100000);
  const master = ready ? ro.query("select name from sqlite_master", []) : null;
  check(
    "sqlite-readonly-empty",
    ready && master !== null && master.length === 0,
    "imported empty snapshot opens read-only with no schema rows"
  );
  ro.close();

  const invalid = openReadOnly(store.root(), "report.txt");
  const invalidReady = await until(
    () => invalid.ready() || invalid.error().length > 0,
    100000
  );
  check(
    "sqlite-readonly-invalid",
    invalidReady && !invalid.ready() && invalid.error().length > 0,
    "non-SQLite snapshot reports an open error"
  );

  store.remove("snapshot.db");
}
