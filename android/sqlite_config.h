#ifndef ZIRAN_SQLITE_CONFIG_H
#define ZIRAN_SQLITE_CONFIG_H

/* Keep the SQL language, transactions, durability, mutexes and serialized
 * database API, including WAL for app databases written by earlier versions.
 * Optional FTS and R-tree extensions stay disabled. Linux uses the installed library
 * and Windows the one from sqlite.org, so apps expect their JSON and mathematical
 * functions here too: tests/runtime/sqlite_sql.py. */
#define SQLITE_ENABLE_MATH_FUNCTIONS 1
#define SQLITE_DEFAULT_MEMSTATUS 0
#define SQLITE_DEFAULT_AUTOVACUUM 0

#define SQLITE_OMIT_AUTHORIZATION 1
#define SQLITE_OMIT_AUTOVACUUM 1
#define SQLITE_OMIT_COMPILEOPTION_DIAGS 1
#define SQLITE_OMIT_COMPLETE 1
#define SQLITE_OMIT_DECLTYPE 1
#define SQLITE_OMIT_DEPRECATED 1
#define SQLITE_OMIT_EXPLAIN 1
#define SQLITE_OMIT_GET_TABLE 1
#define SQLITE_OMIT_LOAD_EXTENSION 1
#define SQLITE_OMIT_PROGRESS_CALLBACK 1
#define SQLITE_OMIT_SHARED_CACHE 1
#define SQLITE_OMIT_TCL_VARIABLE 1
#define SQLITE_OMIT_TRACE 1
#define SQLITE_OMIT_UTF16 1

#endif
