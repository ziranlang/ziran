# Document storage

`documents(namespace)` supplies synchronous `read(name)`, `write(name,text)` and
`remove(name)` operations through an optional host service. Importing only storage
interfaces does not select a provider. The execution core has no document hooks
or filesystem implementation.

Native and Android providers keep the existing document paths under
`$XDG_DATA_HOME/ziran/<namespace>/`, or `$HOME/.local/share/ziran/<namespace>/`.
Android's host supplies its private data directory. Browser documents keep their
existing `ziran:<namespace>:document:<name>` localStorage keys. No files or account
data are migrated by this module.

Names contain nonempty ASCII letters, digits, `_`, `-` and `.`, excluding `.` and
`..`. Missing reads succeed with `missing:true`; invalid names, unavailable hosts,
invalid UTF-8 and IO failures report failure. Writes preserve embedded NULs in the
document text, create private directories/files, sync a temporary file and replace
its destination atomically. Removal succeeds for an already missing document and
syncs the parent directory after deleting an existing native file. These operations
do not provide compare-and-swap or transactions across several documents.

`DocumentStorage` is the read/write contract; `RemovableDocuments` also supports
removal. Hosts may supply their own implementations. `accountDocuments(storage,
{owner,node})` captures an exact identity/server pair and prefixes names with its
SHA-256 digest. It never selects an account or copies guest data.
