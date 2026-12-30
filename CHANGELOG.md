# Changelog
## [Unreleased]
- On web pages, a function read from `window`, such as `window.alert` or `window.setTimeout`, is the same value each time.
- On web pages, `Error.prototype.stack` can be read and set as in current engines, and reading through a `Proxy` calls only the handlers it should.
- Typed Go programs can use `maps.Clone`, `crypto/rand.Read` and `math/rand/v2.ChaCha8`.
- Go supports directory listings, `os.Root`, `os.RemoveAll`, `syscall.Unlinkat`, file locks, offset reads and checks for file identity and free space.
- Go programs can capture child output, update the environment and read the working directory, symlink targets and kernel version. C and Go can read child resource usage with `wait4` on Linux.
- Go supports nonblocking pipes, `sendfile`, `splice`, Unix socket pairs, abstract listeners, batched datagrams and network interface queries. Goroutines can wait for descriptor readiness, deadlines and close.
- Go programs can signal child processes and receive signals raised inside the image.
- Java lambdas using `Comparator<String>` and other generic functional interfaces compile again with the Android SDK.
- Text fields respect page borders and align their first line with nearby labels, including in nested flex and grid layouts.
- Rounded corners now stay with grid items as they scroll.
- Views with more than 65,536 elements keep running and show omitted content when space becomes available.
- CSS now applies nested `@media` and `@supports` rules in order and skips unsupported rules without losing the rest of the stylesheet.
- Windows apps follow the system theme and reduced motion settings, stay maximized across redraws and can offer a maximize button.
- Opening a Windows `.zx` program from Explorer now shows startup errors without opening an extra console.
- Compile C files to Linux programs with `ziran cc`, without another compiler, assembler or linker. Ziran builds its own compiler with it: `make SELF=1`, which replaces `make FTLC=1`.
- Tapping a web app on Android no longer tints its whole page blue.
- CSS `text-shadow` draws, and `align-content` moves the lines of a block.
- Native C and Go programs run up to 50 times faster when they call library code or pass small structs around. Go searches and counts bytes eight at a time. The typed Go compiler avoids copies for map lookups, integer map writes and read-only byte arguments and allocates fewer temporary formatting arguments and reflected pointers. Missing Go implementations now point to the calling code.
- Apps can load native SQLite extensions when `ziran.toml` sets `native_extensions = "sqlite"`.
- Programs connect to MariaDB and MySQL servers with Ziran's own client, so apps need no database library.
- Native programs no longer stop with "stack overflow" in a function that begins with a loop.
- TypeScript that tests a generic value for `undefined` more than once compiles, as it does in `tsc`.
## [0.13.1] - 2026-12-29
- Large apps keep their compiled machine code between launches on 64-bit x86 Linux.
- Link Python and C package images together when they share files that wait on the task scheduler.
- Python web pages that call `input()` can also create page elements.
- On Android, a long press opens the menu of an `onContextMenu` handler that returns true.
