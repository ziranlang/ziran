"""Fast failure-path checks. No changes to the shared compiler checkout."""
import json
from pathlib import Path
import subprocess
import tempfile
import unittest
from unittest.mock import patch

import frontend_links
import modular


class Dependencies(unittest.TestCase):
    def test_growth(self):
        exports = frontend_links.symbols()
        for path, addition in [
            ('semantics/checking/check.c', 'ends(path, ".java")'),
            ('semantics/checking/check.c', 'strcmp(extension, ".java")'),
            ('semantics/checking/check.c', '#include "../../frontends/java/parser.h"'),
            ('codegen/lower.c', 'java_parse(frontend, source);'),
            ('codegen/lower.c', 'path_ends(m, ".py")'),
            ('codegen/link.c', 'python_module(m)'),
            ('driver/main.c', 'python_read_script(script)'),
            ('semantics/binding/modules.c', 'python_script_inputs(f, script)'),
            ('core/source.h', 'int lua_extra;'),
        ]:
            with self.subTest(addition=addition):
                text = (frontend_links.COMPILER / path).read_text()
                before = frontend_links.references(path, text, exports)
                after = frontend_links.references(path, text + '\n' + addition, exports)
                self.assertEqual(sum((after - before).values()), 1)
                with self.assertRaisesRegex(SystemExit, 'new frontend references'):
                    frontend_links.check({path: after})

    def test_line_splicing(self):
        text = '// comment\\\npython_module();\njava_\\\r\nparse();\n'
        counts = frontend_links.references('codegen/lower.c', text, {'java_parse', 'python_module'})
        self.assertEqual(counts, {'symbol java_parse': 1})

    def test_missing_tree_unit(self):
        paths = ['src/compiler/frontends/typescript/parser.c', 'src/compiler/codegen/lower.c']
        with patch.object(modular.bootstrap, 'sources', return_value=paths):
            with self.assertRaisesRegex(RuntimeError, 'missing tree pipeline units'):
                modular.selection(['typescript'])

    def test_unwanted_sources(self):
        for extra in ('frontends/java/parser.c', 'codegen/lower.c'):
            paths = ['src/compiler/frontends/c99/c99.c', 'src/compiler/' + extra]
            with patch.object(modular.bootstrap, 'sources', return_value=paths):
                with self.assertRaises(RuntimeError):
                    modular.selection(['c99'])


class Identity(unittest.TestCase):
    def test_replay_requires_records_and_equal_bytes(self):
        with tempfile.TemporaryDirectory() as directory:
            work = Path(directory)
            (work / 'main.go').write_text('package main')
            for failure in ('parsed', 'absent', 'different'):
                def build(command, *, env, **kwargs):
                    replay = 'ZIRAN_PRELINK_READ' in env
                    command[-1].write_bytes(b'changed' if replay and failure == 'different' else b'same')
                    records = [dict(phase='c99.modules.parsed', count=int(not replay or failure == 'parsed'),
                                    self_ns=0, module=''),
                               dict(phase='library.records.read', count=int(replay and failure != 'absent'),
                                    self_ns=0, module='')]
                    profile = dict(compiler_profile=1, records=records, incomplete=False,
                                   elapsed_ns=1, unscoped_ns=1)
                    return subprocess.CompletedProcess(command, 0, stderr=json.dumps(profile).encode())

                message = 'differs from native' if failure == 'different' else 'replay parsed'
                with self.subTest(failure=failure), patch.object(subprocess, 'run', side_effect=build):
                    with self.assertRaisesRegex(RuntimeError, message):
                        modular.profile(work, 'go', {})

    def test_same_stdout_different_image(self):
        with tempfile.TemporaryDirectory() as directory:
            work = Path(directory)
            source = work / 'main.c'
            source.write_text('int main(void) { return 0; }')
            images = {'guest': work / 'selected.zx', 'reference-guest': work / 'complete.zx'}

            def build(command, env):
                if 'build' in command:
                    command[-1].write_bytes(b'changed' if images['reference-guest'] in command else b'same')
                return {'ms': 1}, b''

            with patch.object(modular, 'timed', side_effect=build):
                with self.assertRaisesRegex(RuntimeError, 'reference-guest output differs'):
                    modular.compare(work, ('case', source, b''), images, 1, {})


if __name__ == '__main__':
    unittest.main()
