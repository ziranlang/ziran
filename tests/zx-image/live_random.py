#!/usr/bin/env python3
"""Random programs, interpreted and translated.

usage: live_random.py [--programs COUNT] [--changes COUNT] [--seed FIRST] [--keep FOLDER]

Writes programs in JavaScript, TypeScript and C that end soon and print what they
computed. Each must print the same natively and in all ways of live_code.py. Then
instructions of each image are changed after the reader has checked them
(live_changes.h), and the interpreted and the translated run must still agree.
--keep writes the programs that failed to FOLDER."""
import argparse
import collections
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import random
import shutil
import tempfile

from live_code import MODES, ROOT, engine, outcome, run

NUMBERS = ["0", "1", "2", "3", "7", "31", "255", "-1", "-0", "0.5", "1.5", "-2.25", "1e10",
           "2147483647", "4294967295", "-2147483648", "NaN", "Infinity", "1e-7", "1e300"]
TEXTS = ['""', '"a"', '"x"', '"12"', '"length"', '"zoë"', '"7"', '"key"']
FIELDS = ["a", "b", "x", "y", "count", "length"]


class Script:
    """A JavaScript program, or a TypeScript one whose numbers have a type."""

    def __init__(self, dice, typed):
        self.dice, self.typed, self.lines, self.names, self.loops = dice, typed, [], [], 0

    def pick(self, *choices):
        return self.dice.choice(choices)

    def number(self, depth):
        roll = self.dice.random()
        if depth <= 0 or roll < 0.2:
            return self.pick(self.dice.choice(NUMBERS), *self.numbers, *self.numbers)
        if roll < 0.6:
            mark = self.pick("+", "-", "*", "/", "%", "+", "-", "*")
            return f"({self.number(depth - 1)} {mark} {self.number(depth - 1)})"
        if roll < 0.8:
            mark = self.pick("|", "&", "^", "<<", ">>", ">>>")
            return f"({self.number(depth - 1)} {mark} {self.number(depth - 1)})"
        if roll < 0.86:
            return f"({self.truth(depth - 1)} ? {self.number(depth - 1)} : {self.number(depth - 1)})"
        if roll < 0.9:
            return self.pick("-", "~", "+") + f"({self.number(depth - 1)})"
        if roll < 0.95:
            call = self.pick("Math.floor", "Math.abs", "Math.sqrt", "Math.trunc")
            return f"{call}({self.number(depth - 1)})"
        if self.typed:
            return f"bytes[{self.number(depth - 1)} & 15]!" if self.dice.random() < 0.5 else (
                f"point.{self.pick('x', 'y')}")
        return f"Number({self.any(depth - 1)})"

    def truth(self, depth):
        roll = self.dice.random()
        if depth <= 0 or roll < 0.1:
            return self.pick("true", "false")
        if roll < 0.7:
            mark = self.pick("<", "<=", ">", ">=", "===", "!==")
            # TypeScript refuses to compare two different constants.
            left = self.pick(*self.numbers) if self.typed else self.number(depth - 1)
            return f"({left} {mark} {self.number(depth - 1)})"
        if roll < 0.9:
            mark = self.pick("&&", "||")
            return f"({self.truth(depth - 1)} {mark} {self.truth(depth - 1)})"
        return f"!{self.truth(depth - 1)}"

    def any(self, depth):
        if self.typed:
            return self.number(depth)
        roll = self.dice.random()
        if depth <= 0 or roll < 0.15:
            return self.pick(*NUMBERS[:12], *TEXTS, "null", "undefined", "true", "list", "record",
                             *self.names, *self.names, *self.names)
        if roll < 0.4:
            return self.number(depth)
        if roll < 0.5:
            return self.truth(depth)
        if roll < 0.6:
            return f"short({self.any(depth - 1)} + {self.any(depth - 1)})"
        if roll < 0.68:
            return f"record.{self.pick(*FIELDS)}"
        if roll < 0.76:
            return f"list[{self.any(depth - 1)}]"
        if roll < 0.8:
            return f"record[{self.any(depth - 1)}]"
        if roll < 0.85:
            return f"typeof {self.any(depth - 1)}"
        if roll < 0.9:
            mark = self.pick("==", "!=", "<", ">=", "===", "&&", "||", "??")
            return f"(({self.any(depth - 1)}) {mark} ({self.any(depth - 1)}))"
        if roll < 0.94:
            return f"[{self.any(depth - 1)}, {self.any(depth - 1)}].length"
        if roll < 0.97:
            return f"({{ a: {self.any(depth - 1)}, x: {self.any(depth - 1)} }}).x"
        return f"(() => {self.any(depth - 1)})()"

    @property
    def numbers(self):
        return self.names if self.typed else ["index" if self.loops else "4"]

    def callee(self):
        return self.pick(*[f"f{k}" for k in range(self.function)]) if self.function else None

    def statement(self, depth, indent):
        pad, roll = "  " * indent, self.dice.random()
        name = self.pick(*self.names)
        if depth <= 0 or roll < 0.35:
            mark = self.pick("=", "=", "+=", "-=", "*=") if self.typed else "="
            value = self.any(3)
            self.lines.append(f"{pad}{name} {mark} {value if self.typed else f'short({value})'};")
        elif roll < 0.5:
            place = (self.pick(f"bytes[{self.number(1)} & 15]", "point.x", "point.y")
                     if self.typed else
                     self.pick(f"record.{self.pick(*FIELDS[:5])}", f"list[{self.number(1)} & 7]",
                               f"record[{self.pick(*TEXTS)}]"))
            self.lines.append(f"{pad}{place} = {self.any(2)};")
        elif roll < 0.7:
            self.lines.append(f"{pad}if ({self.truth(2)}) {{")
            self.block(depth - 1, indent + 1)
            if self.dice.random() < 0.5:
                self.lines.append(f"{pad}}} else {{")
                self.block(depth - 1, indent + 1)
            self.lines.append(pad + "}")
        elif roll < 0.9 and self.loops < 2:
            self.loops += 1
            turn = f"i{self.loops}"
            self.lines.append(f"{pad}for (let {turn} = 0; {turn} < {self.dice.randint(1, 14)}; "
                              f"{turn}++) {{")
            self.names.append(turn)
            before, self.names = self.names, [n for n in self.names]
            self.lines.append(f"{pad}  {'' if self.typed else 'index = ' + turn + ';'}")
            # The counter is read, never written, so the loop ends.
            self.names = [n for n in before if not n.startswith("i")] or before
            readable = self.names + [turn]
            for _ in range(self.dice.randint(1, 3)):
                self.lines.append(f"{pad}  {self.pick(*self.names)} = "
                                  + (f"{self.number(2)} + {self.pick(*readable)};" if self.typed
                                     else f"short({self.any(2)} + {self.pick(*readable)});"))
                self.statement(depth - 1, indent + 1)
            if self.dice.random() < 0.3:
                self.lines.append(f"{pad}  if ({self.truth(1)}) {self.pick('break', 'continue')};")
            self.names = [n for n in before if n != turn]
            self.lines.append(pad + "}")
            self.loops -= 1
        elif roll < 0.95 and not self.typed:
            self.lines += [f"{pad}try {{", f"{pad}  if ({self.truth(1)}) throw {self.any(1)};"]
            self.block(depth - 1, indent + 1)
            self.lines += [f"{pad}}} catch (error) {{",
                           f"{pad}  {name} = error instanceof Error ? error.name : error;", pad + "}"]
        elif self.function:
            call = f"{self.callee()}({self.any(1)}, {self.any(1)})"
            self.lines.append(f"{pad}{name} = {call if self.typed else f'short({call})'};")

    def block(self, depth, indent):
        for _ in range(self.dice.randint(1, 3)):
            self.statement(depth, indent)

    def text(self):
        note = ": number" if self.typed else ""
        if self.typed:
            self.lines += ["const bytes = new Uint8Array(16);",
                           "class Point { x = 1; y = 2.5; }", "const point = new Point();"]
        else:
            self.lines += [
                "let index = 0;", 'const list = [1, 2.5, "three", null, , true, [6], { x: 7 }];',
                'const record = { a: 1, b: "two", x: 3.5, y: null };',
                'const short = (value) => typeof value === "string" ? value.slice(0, 20) : value;',
                'const show = (value) => typeof value === "object" && value !== null',
                "  ? Object.keys(value).join() : String(value) + (Object.is(value, -0) ? '-' : '');"]
        count = self.dice.randint(2, 4)
        for self.function in range(count):
            self.lines.append(f"function f{self.function}(p{note}, q{note}){note} {{")
            self.names = ["p", "q", "r", "s"]
            self.lines.append(f"  let r{note} = {self.dice.choice(NUMBERS)}, s{note} = 1;")
            self.block(3, 1)
            self.lines += [f"  return {self.any(2)};", "}"]
        self.lines.append("for (let turn = 0; turn < 6; turn++) {")
        for k in range(count):
            first, second = (self.pick("turn", "turn * 1.5", "-turn", *NUMBERS[:8])
                             for _ in range(2))
            call = f"f{k}({first}, {second})"
            self.lines.append(f"  console.log({k}, " + (f"String({call})" if self.typed else
                              f"(() => {{ try {{ return show({call}); }} catch (error) "
                              "{ return error.name; } })()") + ");")
        self.lines.append("}")
        self.lines.append("console.log(bytes.join(), String(point.x), String(point.y));"
                          if self.typed else
                          "console.log(list.map(show).join('|'), Object.values(record).map(show).join('|'));")
        return "\n".join(self.lines) + "\n"


WORDS = {"int": 32, "unsigned": 32, "long long": 64, "unsigned long long": 64}


class Portable:
    """A C program without undefined behavior: signed values are computed unsigned."""

    def __init__(self, dice):
        self.dice, self.lines, self.loops, self.function = dice, [], 0, 0
        self.kinds = {}

    def constant(self, kind):
        if kind in WORDS:
            value = self.dice.choice([0, 1, 2, 5, 31, 255, 65535, 2**31 - 1, 2**31, 2**32 - 1,
                                      self.dice.getrandbits(WORDS[kind])])
            value &= 2 ** WORDS[kind] - 1
            return f"(({kind}){value}{'ull' if WORDS[kind] == 64 else 'u'})"
        return f"(({kind}){self.dice.choice([0.0, 1.0, -1.5, 0.25, 1e6, -3e9, 7.125])})"

    def value(self, kind, depth):
        roll = self.dice.random()
        names = [name for name, other in self.kinds.items() if other == kind]
        if depth <= 0 or roll < 0.25:
            return self.dice.choice(names * 3 + [self.constant(kind)])
        if roll < 0.4:
            return self.converted(kind, depth)
        if roll < 0.48:
            return (f"({self.truth(depth - 1)} ? {self.value(kind, depth - 1)} : "
                    f"{self.value(kind, depth - 1)})")
        x, y = self.value(kind, depth - 1), self.value(kind, depth - 1)
        if kind not in WORDS:
            return f"({x} {self.dice.choice('+-*/')} {y})"
        big = "unsigned long long" if WORDS[kind] == 64 else "unsigned"
        if roll < 0.75:
            return f"(({kind})(({big}){x} {self.dice.choice('+-*&|^')} ({big}){y}))"
        if roll < 0.88:
            mark = self.dice.choice(["<<", ">>"])
            left = f"({big}){x}" if mark == "<<" else x
            return f"(({kind})({left} {mark} (({big}){y} & {WORDS[kind] - 1})))"
        return f"(({kind})(({big}){x} {self.dice.choice('/%')} (({big}){y} | 1)))"

    def converted(self, kind, depth):
        other = self.dice.choice([k for k in [*WORDS, "float", "double"] if k != kind])
        value = self.value(other, depth - 1)
        if kind in WORDS and other not in WORDS:
            # Only values that fit may become integers.
            return f"(({kind})({value} > -1000 && {value} < 1000 ? ({value} < 0 ? -({value}) : {value}) : 7))"
        return f"(({kind}){value})"

    def truth(self, depth):
        kind = self.dice.choice([*WORDS, "float", "double"])
        mark = self.dice.choice(["<", "<=", ">", ">=", "==", "!="])
        return f"({self.value(kind, depth - 1)} {mark} {self.value(kind, depth - 1)})"

    def statement(self, depth, indent):
        pad, roll = "  " * indent, self.dice.random()
        name = self.dice.choice([n for n in self.kinds if not n.startswith("i")])
        kind = self.kinds[name]
        if depth <= 0 or roll < 0.4:
            self.lines.append(f"{pad}{name} = {self.value(kind, 3)};")
        elif roll < 0.6:
            size = self.dice.choice(["unsigned char", "short", "unsigned", "double"])
            place = f"(({size} *)memory)[{self.value('unsigned', 1)} & 31]"
            if self.dice.random() < 0.5 or size == "double":
                target = "double" if size == "double" else "int"
                self.lines.append(f"{pad}{place} = ({size}){self.value(target, 2)};"
                                  if size == "double" else
                                  f"{pad}{place} = ({size})({self.value('unsigned', 2)});")
            else:
                self.lines.append(f"{pad}{name} = ({kind}){place};" if kind in WORDS else
                                  f"{pad}{name} = ({kind})(int){place};")
        elif roll < 0.75:
            self.lines.append(f"{pad}if {self.truth(2)} {{")
            self.block(depth - 1, indent + 1)
            self.lines.append(f"{pad}}} else {{")
            self.block(depth - 1, indent + 1)
            self.lines.append(pad + "}")
        elif roll < 0.92 and self.loops < 2:
            self.loops += 1
            turn = f"i{self.loops}"
            self.lines.append(f"{pad}for (int {turn} = 0; {turn} < {self.dice.randint(1, 12)}; "
                              f"{turn}++) {{")
            self.kinds[turn] = "int"
            self.block(depth - 1, indent + 1)
            del self.kinds[turn]
            self.lines.append(pad + "}")
            self.loops -= 1
        elif self.function:
            other = self.dice.randrange(self.function)
            values = [self.value(k, 1) for k in ("int", "unsigned long long", "double")]
            self.lines.append(f"{pad}d = f{other}({', '.join(values)});")

    def block(self, depth, indent):
        for _ in range(self.dice.randint(1, 3)):
            self.statement(depth, indent)

    def text(self):
        self.lines += ["#include <stdio.h>", "#include <string.h>", "", "static double space[32];",
                       "static unsigned char *memory = (unsigned char *)space;", "",
                       "static void show(double value) {", "  unsigned long long bits;",
                       "  if (value != value) {", '    printf("nan ");', "    return;", "  }",
                       "  memcpy(&bits, &value, sizeof bits);",
                       '  printf("%x%08x ", (unsigned)(bits >> 32), (unsigned)bits);', "}", ""]
        count = self.dice.randint(2, 4)
        for self.function in range(count):
            self.kinds = {"a": "int", "b": "unsigned long long", "d": "double"}
            self.lines.append(f"static double f{self.function}(int a, unsigned long long b, double d) {{")
            for name, kind in (("u", "unsigned"), ("l", "long long"), ("f", "float")):
                self.lines.append(f"  {kind} {name} = {self.constant(kind)};")
                self.kinds[name] = kind
            self.block(3, 1)
            self.lines += ["  return d + (double)a + (double)u + (double)(unsigned)b + (double)f + "
                           "(double)(int)l;", "}", ""]
        self.lines += ["int main(void) {", "  for (int turn = 0; turn < 5; turn++) {"]
        self.lines += [f"    show(f{k}(turn - 2, (unsigned long long)turn << 30, turn * 0.75));"
                       for k in range(count)]
        self.lines += ["  }", "  for (int i = 0; i < 32; i++) {", "    show(space[i]);", "  }",
                       '  printf("\\n");', "  return 0;", "}"]
        return "\n".join(self.lines) + "\n"


def program(seed):
    dice = random.Random(seed)
    kind = ("js", "ts", "c")[seed % 3]
    maker = Portable(dice) if kind == "c" else Script(dice, kind == "ts")
    return kind, maker.text()


def check(start, work, seed, changes):
    kind, text = program(seed)
    source = work / f"random{seed}.{kind}"
    source.write_text(text)
    image = source.with_suffix(".zx")
    built = run([ROOT / "build/ziran-compile", "build", source, "--target", "zx", "-o", image],
                cwd=ROOT)
    if built.returncode:
        return seed, source, "not built", [built.stderr.decode()[-300:]]
    wrong = []
    native = outcome([ROOT / "build/ziran-run", image], 20)
    results = {mode: outcome(["node", start, mode, image], 20) for mode in MODES}
    for mode, got in results.items():
        if got[:2] != native[:2]:
            wrong.append(f"{mode}: {got[:3]}\n    expected {native[:3]}")
    kinds = collections.Counter(["programs that stop early"] if native[1] else [])
    for change in range(1, changes + 1):
        plain, translated = (outcome(["node", start, f"{mode}+{seed * 1000 + change}", image], 8)
                             for mode in ("off", "all"))
        kinds["changes"] += 1
        kinds["changes that matter"] += plain[:2] != results["off"][:2]
        kinds["changes that never end"] += plain[1] == translated[1] == "time"
        if plain[:3] != translated[:3]:
            wrong.append(f"change {seed * 1000 + change}: {plain[:3]}\n    all {translated[:3]}")
    image.unlink()
    return seed, source, kinds, wrong


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--programs", type=int, default=60)
    parser.add_argument("--changes", type=int, default=10)
    parser.add_argument("--seed", type=int, default=1)
    parser.add_argument("--keep")
    options = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="live-") as folder:
        work = Path(folder).resolve()
        start = engine(work)
        seeds = range(options.seed, options.seed + options.programs)
        with ThreadPoolExecutor(4) as pool:
            done = list(pool.map(lambda seed: check(start, work, seed, options.changes), seeds))
        failed = [(seed, source, wrong) for seed, source, _, wrong in done if wrong]
        for seed, source, wrong in failed:
            print(f"FAIL {source.name}: " + "\n  ".join(wrong))
            if options.keep:
                Path(options.keep).mkdir(parents=True, exist_ok=True)
                shutil.copy(source, options.keep)
        if failed:
            raise SystemExit(f"FAIL {len(failed)} of {len(done)} programs")
    total = sum((kinds for _, _, kinds, _ in done), collections.Counter())
    print(f"PASS {len(done)} random programs run the same interpreted and translated: "
          + ", ".join(f"{count} {name}" for name, count in total.items()))


if __name__ == "__main__":
    main()
