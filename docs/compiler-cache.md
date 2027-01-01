# Build folders

Every module has one build folder, `build/`, and it holds only what belongs to the latest version
of the module. A new build replaces the old results, so the folder does not grow. An app is a
module too. Git ignores the folder, and `ziran clean` removes it.

| Place | What lies there |
| --- | --- |
| `build/` | the results you asked for, such as `build/app.zx` or `build/app` |
| `build/parts/TARGET/` | the compiled parts of the module for Linux, Windows, one Android processor or the web |
| `build/parts/TARGET/ENTRY/` | what belongs to one program of the module |
| `build/parts/run/` | machine code and notes of `ziran run`, which make the next start fast |
| `modules/` of an app | the packages of its `ziran.lock`, each once |
| `build/tools/` of the SDK | downloaded or built tools, in the version that this Ziran needs |

Names are fixed: they contain no version and no checksum. Beside each part a small note, for
example `dom.c.o.from`, says what it was made from: the compiler, its options and the content of
every file it read. If that is still the same, the part is used again. Otherwise it is built and
replaces the old one.

An app uses the parts in the build folders of the modules it imports and does not copy them. So
two apps beside each other compile a module once. Packages that an app downloads have their parts
in `modules/OWNER/NAME/build/`, and an update replaces both.

For a single file outside any project, its folder counts as the module. It gets a `build/` folder
only when you build into one, or when `ziran run` has something to keep: for a Python script, or
for a program with much to compute.

## Interrupted and simultaneous builds

A part is written under a temporary name in its folder and renamed when it is complete. A build
that fails or is killed leaves the last good part, and the next one removes what was unfinished.

Two builds of one module follow each other: the second waits for that module only and then uses
the finished parts. Builds of other modules do not wait.

## Installed apps

An installed app has its machine code in one file beside it. An update of the app replaces it.

## Older versions

Up to version 0.14 Ziran kept build results of all projects in `~/.cache/ziran`. Such a version
can run beside this one. `ziran install` and `ziran update` remove the old results of their
project. Once a day they also remove what no older version has used lately: single results after
two days, packages and tools after two weeks. Files of apps stay.

## Checks

```sh
python3 tests/build_folders.py  # after many changes the folders hold what one fresh build leaves
python3 tests/build_places.py   # no source writes build results anywhere else
python3 tests/old_cache.py      # what older versions left is cleared
```
