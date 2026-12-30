"""Regression tests for the SDK -> compiler -> frontend revision boundary."""
from unittest import TestCase, main
from unittest.mock import call, patch

import check


class Selection(TestCase):
    @patch('check.git', side_effect=['old-pin', 'new-pin'])
    @patch('check.changes', side_effect=[['CHANGELOG.md', 'src/compiler'], ['frontends/c99']])
    def test_push_range(self, changes, git):
        self.assertEqual(check.select('before', 'HEAD'), ['c99'])
        self.assertEqual(git.call_args_list, [call(check.ROOT, 'rev-parse', f'{ref}:src/compiler')
                                             for ref in ('before', 'HEAD')])
        self.assertEqual(changes.call_args_list, [call(check.ROOT, 'before', 'HEAD'),
                                                  call(check.COMPILER, 'old-pin', 'new-pin')])

    @patch('check.git', side_effect=['old-pin', 'new-pin'])
    @patch('check.changes', side_effect=[['docs/cli.md', 'src/compiler'], ['frontends/go']])
    def test_frontend_with_documentation(self, changes, git):
        self.assertEqual(check.select('before', 'HEAD'), ['go'])

    @patch('check.changes', return_value=['docs/tools.py', 'src/compiler'])
    def test_documentation_tool_is_shared_code(self, changes):
        self.assertIsNone(check.select('before', 'HEAD'))

    @patch('check.git', return_value='old-pin')
    @patch('check.changes', side_effect=[['src/compiler'], ['frontends/c99']])
    def test_working_tree(self, changes, git):
        self.assertEqual(check.select(), ['c99'])
        changes.assert_called_with(check.COMPILER, 'old-pin', None)

    @patch('check.changes', return_value=['src/compiler', 'src/app.h'])
    def test_shared(self, changes):
        self.assertIsNone(check.select('before', 'HEAD'))

    @patch('check.check')
    @patch('check.select', return_value=['c99'])
    @patch('check.sys.argv', ['check.py'])
    def test_c_only_dispatch(self, select, run):
        check.main()
        run.assert_called_once_with(['c99'])


if __name__ == '__main__':
    main()
