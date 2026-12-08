# Text file selection

`text.ts` binds the optional `files` service. `openText(picker, maxBytes)` and
`saveText(picker, name, text)` start a system file operation and return an ID.
The picker supplies its title, confirmation/cancellation labels and one to eight
MIME types. Use app translations for those labels. A save name is a basename,
not a path. Text must be valid Unicode; lone UTF-16 surrogates fail explicitly.

`poll(id)` returns pending, done with the selected basename and text, cancelled,
or an error. Saves return an empty text field after writing and closing the
destination. Open limits count UTF-8 bytes, from 1 byte to 1 MiB (64 KiB by
default); saves allow up to 1 MiB. Malformed UTF-8 and oversized input fail
without delivering partial text. A UTF-8 BOM and embedded NUL are preserved.

One operation is active per runtime. IDs increase and are never reused during
that runtime. Poll consumes a terminal result once. `cancel(id)` consumes the
operation immediately and abandons any later result; a worker or system picker
may still need to finish before the next operation can start. Cancellation does
not promise to undo an accepted write. Provider disposal cancels its own work.
No background service or storage permission is requested.

The native provider uses GTK 3 for its file dialog and a GTask for bounded file
I/O. Only importing this service adds GTK; the execution core and other apps
keep their existing dependencies. Poll pumps GTK events without running a
nested dialog loop. Attach polling to an active view's `onFrame` while a request
is pending. Native saves replace the chosen destination through GIO with
private creation permissions and GTK overwrite confirmation.

Android uses the Storage Access Framework (`OPEN_DOCUMENT`/`CREATE_DOCUMENT`),
the owning `ResultActivity`, scoped URI grants and one owned I/O thread. It
retains no document permission after the operation. Runtime disposal cancels
and joins that thread. A document provider controls the durability and atomicity
of its writes; success means the stream was written and closed successfully.

Browsers open files through a file input and save through the File System Access
save picker. Call from a user gesture. Save requires a secure context and browser
support; unsupported or policy-blocked operations fail explicitly. There is no
download-link substitute that could report a save before the file was written.
Cancelling a browser request abandons its result; browser APIs cannot always
dismiss a picker programmatically. In the Ziran editor preview, the provider
uses the extension's injected `ziranPickText(query, signal)` bridge instead of
browser pickers. The extension shows the editor's file dialogs and performs
bounded local reads and completed writes. Its dialogs supply OS cancellation
labels and do not expose MIME filters. Nonlocal URI schemes fail explicitly.

The platform contracts are documented by [GTK](https://docs.gtk.org/gtk3/class.FileChooserDialog.html),
[Android](https://developer.android.com/training/data-storage/shared/documents-files)
and the [File System Access specification](https://wicg.github.io/file-system-access/).
