#!/usr/bin/env python3
"""Programs that read lines on a web page, in both page engines.

Each program runs in headless Chromium, where the test answers or cancels every
dialog. The dialogs must show the program's own question, one for each line it
reads, and the console must match what a terminal gets. A cancelled dialog is
the end of the input. An error nobody catches is shown on the page.
"""

from concurrent.futures import ThreadPoolExecutor
import json
import os
import re
from pathlib import Path
import subprocess
import sys
import tempfile

from web_budget import web_workers

ROOT = Path(__file__).resolve().parents[2]
BUILD = Path(os.environ.get("BUILD_DIR", ROOT / "build"))
DRIVER = Path(__file__).with_name("web_input.mjs")
ENVIRONMENT = dict(os.environ, ZIRAN_ROOT=str(ROOT), HARMONY_DESKTOP_RECOVERY="0")
for variable in ("DISPLAY", "WAYLAND_DISPLAY", "XAUTHORITY", "DBUS_SESSION_BUS_ADDRESS"):
    ENVIRONMENT.pop(variable, None)

PYTHON = '''print("start")
name = input("Имя? ")
print("got", repr(name))
print(repr(input()), repr(input("Two\\nlines? ")))
for i in range(2):
    try:
        input("Again? ")
    except Exception as error:
        print(type(error).__name__, error)
print("end", input("Last? "))
'''
C = '''#include <stdio.h>
int main(void) {
  char line[8];
  int number = 0;
  printf("Name? ");
  if (fgets(line, sizeof line, stdin)) printf("got %s\\n", line);
  if (fgets(line, sizeof line, stdin)) printf("rest %s", line);
  printf("Number? ");
  if (scanf("%d", &number) == 1) printf("%d\\n", number * 2);
  getchar();
  printf("More? ");
  printf("%s\\n", fgets(line, sizeof line, stdin) ? line : "none");
  return 0;
}
'''
LUA = '''io.write("Name? ")
local name = io.read()
print("got " .. name, #name)
io.write("Number? ")
print(io.read("*n") * 2, io.read())
io.write("More? ")
print(io.read())
io.write("Again? ")
print(io.read("*l"))
'''
# Programs run in the Wasm engine. One that creates elements of the page runs in the
# browser runner: the engine has none, and its build would stop.
PAGE = 'export function use() {\n  document.createElement("p");\n}\n'
PAGE_MODULE = '#include <ziran_value.h>\nvoid use(void) { zxv_call0(zxv_import("./page.ts", "use")); }\n'
PAGE_USE = 'import page\npage.use()\n'
UNCAUGHT = 'print("start")\ninput("Name? ")\nprint("never")\n'

PYTHON_OUTPUT = """start
Имя? got 'Ána 😀'
Two
lines? '' 'x'
Again? EOFError EOF when reading a line
Again? EOFError EOF when reading a line
Last? end z"""
C_OUTPUT = """Name? got long an
rest swer
Number? 42
More? none"""
LUA_OUTPUT = """Name? got Ána\t4
Number? 42\t tail
More? nil
Again? z"""

# Source, runs in the Wasm engine, answers (None cancels), questions, console
# output and expected page text pattern.
PYTHON_ANSWERS = ["Ána 😀", "", "x", None, None, "z"]
PYTHON_QUESTIONS = ["Имя? ", "", "lines? ", "Again? ", "Again? ", "Last? "]
# The Wasm engine also reports internal ZX frames. Their indices depend on
# linkage, but both engines must identify the input call in the source.
END = r"EOFError: EOF when reading a line\nstack traceback:\n"
INTERNAL = r"(?:    at [^\n]+ \([^\n]+, ZX function \d+\)\n)+"
PROGRAMS = {
    "python": ("py", PYTHON, True, PYTHON_ANSWERS, PYTHON_QUESTIONS, PYTHON_OUTPUT, ""),
    "pythonpage": ("py", PAGE_USE + PYTHON, False, PYTHON_ANSWERS, PYTHON_QUESTIONS,
                   PYTHON_OUTPUT, ""),
    "c": ("c", C, True, ["long answer", "21", None], ["Name? ", "Number? ", "More? "], C_OUTPUT, ""),
    "lua": ("lua", LUA, True, ["Ána", "21 tail", None, "z"],
            ["Name? ", "Number? ", "More? ", "Again? "], LUA_OUTPUT, ""),
    "uncaught": ("py", UNCAUGHT, True, [None], ["Name? "], "start",
                 END + INTERNAL + r"    at main \(main\.py:2\)"),
    "uncaughtpage": ("py", PAGE_USE + UNCAUGHT, False, [None], ["Name? "], "start",
                     END + r"    at main \(main\.py:4\)"),
}


def run(command, env=ENVIRONMENT):
    return subprocess.run([str(part) for part in command], stdout=subprocess.PIPE, text=True,
                          stderr=subprocess.PIPE, timeout=180, env=env)


def check(work, env, name, kind, text, engine, answers, questions, output, shown):
    page = work / name
    page.mkdir()
    program = work / f"{name}-source"
    program.mkdir()
    (program / "page.ts").write_text(PAGE)
    (program / "page.c").write_text(PAGE_MODULE)
    (program / "ziran.toml").write_text(f'[entries]\nmain = "main.{kind}"\n\n[imports]\npage = "./page.c"\n')
    source = program / f"main.{kind}"
    source.write_text(text)
    built = run([BUILD / "ziran-compile", "build", source, "--target", "web", "-o", page / "index"], env)
    if built.returncode:
        return f"web build failed: {built.stderr[-600:]}"
    if engine and not (page / "index.wasm").is_file():
        return "the build selected the browser runner"
    ran = run(["node", DRIVER, page, json.dumps(answers)])
    if ran.returncode:
        return ran.stderr[-900:]
    seen = json.loads(ran.stdout)
    if seen["questions"] != questions:
        return f"asked {seen['questions']}, expected {questions}"
    if not re.fullmatch(shown, seen["page"].strip()):
        return f"the page shows {seen['page']!r}, expected {shown!r}"
    if seen["console"] != output:
        return f"printed {seen['console']!r}, expected {output!r}"
    return ""


def main():
    workers, env = web_workers(len(PROGRAMS), ENVIRONMENT)
    with tempfile.TemporaryDirectory(prefix="web-input-") as folder, ThreadPoolExecutor(workers) as pool:
        work = Path(folder).resolve()
        jobs = {name: pool.submit(check, work, env, name, *program) for name, program in PROGRAMS.items()}
        failures = [(name, job.result()) for name, job in jobs.items() if job.result()]
    for name, failure in failures:
        print(f"FAIL {name}: {failure}", file=sys.stderr)
    if failures:
        raise SystemExit(f"FAIL: {len(failures)} programs that read input on a page")
    print(f"PASS {len(PROGRAMS)} programs read input on a page")


if __name__ == "__main__":
    main()
