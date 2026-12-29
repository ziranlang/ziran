"""Check how the TypeScript diagnostic runner materializes source projects."""
import unittest

from conformance import project_files


class ProjectPaths(unittest.TestCase):
    def test_preserve_module_extensions(self):
        files = project_files('project.ts', '// @filename: /lib/a.mts\nexport {};\n'
                                            '// @filename: ./main.cts\nimport "./lib/a.mjs";')
        self.assertEqual(files, {'lib/a.mts': 'export {};\n', 'main.cts': 'import "./lib/a.mjs";'})

    def test_reject_collisions_and_nonlocal_paths(self):
        for path in ('./a.ts', '/a.ts', '../other.ts', '././other.ts', '//b.ts',
                     './/other.ts', 'dir/../other.ts', './package.json'):
            with self.subTest(path=path):
                text = f'// @filename: a.ts\n1;\n// @filename: {path}\n2;'
                self.assertIsNone(project_files('project.ts', text))


if __name__ == '__main__':
    unittest.main()
