"""Run Unicode 17 conformance against the public text headers."""

from pathlib import Path
import ctypes as c
import hashlib
import subprocess
import sys
import tempfile
import urllib.request
import zipfile

here = Path(__file__).resolve().parent
text = here.parents[2] / "modules/text"
with tempfile.TemporaryDirectory() as folder:
    tmp = Path(folder)
    path = Path(sys.argv[1]) if len(sys.argv) > 1 else tmp / "UCD.zip"
    if len(sys.argv) == 1:
        urllib.request.urlretrieve(
            "https://www.unicode.org/Public/17.0.0/ucd/UCD.zip", path
        )
    if (
        hashlib.sha256(path.read_bytes()).hexdigest()
        != "2066d1909b2ea93916ce092da1c0ee4808ea3ef8407c94b4f14f5b7eb263d28e"
    ):
        raise ValueError("Unicode archive checksum mismatch")
    z = zipfile.ZipFile(path)
    flags = ["-std=c99", "-O2", "-Wall", "-Wextra", "-Werror", "-I", text]
    subprocess.run([here.parents[2] / "tests/standalone-cc", *flags, here / "bidi.c", "-o", tmp / "bidi"], check=True)
    status = subprocess.run(
        [
            tmp / "bidi",
            z.extract("BidiTest.txt", tmp),
            z.extract("BidiCharacterTest.txt", tmp),
        ]
    ).returncode
    subprocess.run(
        ["cc", *flags, "-fPIC", "-shared", here / "probe.c", "-o", tmp / "probe.so"], check=True
    )
    lib = c.CDLL(str(tmp / "probe.so"))

    def rows(name):
        for line in z.open(name + ".txt"):
            data = line.decode().split("#")[0].strip()
            if data and not data.startswith("@"):
                yield data

    def scalars(seq):
        return [int(v, 16) for v in seq.split()]

    def array(seq):
        return (c.c_uint32 * len(seq))(*seq)

    def transform(seq, m):
        out = (c.c_uint32 * (18 * len(seq)))()
        return out[: lib.transform(array(seq), len(seq), m, out)]

    def report(name, failed, total):
        global status
        print(name, total - failed, "/", total, flush=True)
        status |= int(failed != 0 or not total)

    failed = total = 0
    for row in rows("NormalizationTest"):
        forms = list(map(scalars, row.split(";")[:5]))
        for mode, indices in enumerate(["22244", "11133", "44444", "33333"]):
            for seq, index in zip(forms, indices):
                total += 1
                failed += transform(seq, mode) != forms[int(index)]
    report("NormalizationTest", failed, total)
    for mode, states in enumerate(["CF", "CS", "T"], 4):
        failed = total = 0
        for row in rows("CaseFolding"):
            src, state, dst, _ = map(str.strip, row.split(";"))
            if state in states:
                total += 1
                failed += transform(scalars(src), mode) != scalars(dst)
        report("CaseFolding " + states, failed, total)
    for mode, name in enumerate(["Grapheme", "Word", "Sentence", "Line"]):
        failed = total = 0
        for row in rows("auxiliary/" + name + "BreakTest"):
            fields = row.split()
            seq = [int(v, 16) for v in fields[1::2]]
            out = (c.c_ubyte * (len(seq) + 1))()
            if not lib.boundaries(array(seq), len(seq), mode, out):
                raise MemoryError
            total += 1
            if list(out) != [x == "÷" for x in fields[::2]]:
                failed += 1
                if failed <= 5:
                    print(row, list(out))
        report(name + "BreakTest", failed, total)
    sys.exit(status)
