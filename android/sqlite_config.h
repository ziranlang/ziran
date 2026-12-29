#ifndef ZIRAN_SQLITE_CONFIG_H
#define ZIRAN_SQLITE_CONFIG_H

/* The statement provider needs authorization, UTF-16, declared types,
 * expanded SQL and EXPLAIN metadata. Keep the corresponding SQLite defaults. */
#define SQLITE_DEFAULT_MEMSTATUS 0
#define SQLITE_DEFAULT_AUTOVACUUM 0
#define SQLITE_ENABLE_COLUMN_METADATA 1
#define SQLITE_ENABLE_MATH_FUNCTIONS 1
#define SQLITE_ENABLE_FTS3 1
#define SQLITE_ENABLE_FTS3_PARENTHESIS 1
#define SQLITE_ENABLE_FTS4 1
#define SQLITE_ENABLE_FTS5 1
#define SQLITE_ENABLE_RTREE 1

/* Compile virtual tables into SQLite. SQL must never load external code or
 * register tokenizer pointers, or share caches between connections. */
#define SQLITE_OMIT_LOAD_EXTENSION 1
#define SQLITE_OMIT_SHARED_CACHE 1

#endif
