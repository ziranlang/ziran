"""Use real X11 windows on an isolated display to check pixel capture."""
import subprocess
import time
import unittest
from unittest.mock import Mock, call

from Xlib import X
from Xlib.display import Display

from session import Session, Xvfb, _sanitize_error_classes, _swallow, _terminate_and_reap


class WindowTest(unittest.TestCase):
    def test_reap_after_kill_has_no_second_deadline(self):
        child = Mock()
        child.wait.side_effect = [subprocess.TimeoutExpired('app', 3), -9]
        _terminate_and_reap(child)
        self.assertEqual(child.mock_calls, [call.terminate(), call.wait(timeout=3),
                                            call.kill(), call.wait()])

    def test_unmapped_input_output_helper_is_not_content(self):
        display = Xvfb(Xvfb.free_index())
        self.addCleanup(display.close)
        probe = Display(display.display_name)
        self.addCleanup(probe.close)
        probe.set_error_handler(_swallow)
        probe.screen().root.change_attributes(event_mask=X.SubstructureNotifyMask)
        probe.sync()
        session = Session({}, 'current', [], None, None)
        session.probe = probe
        session.t_launch = time.monotonic()
        app = Display(display.display_name)
        self.addCleanup(app.close)
        _sanitize_error_classes(probe)
        root = app.screen().root
        helper = root.create_window(0, 0, 1, 1, 0, X.CopyFromParent, X.InputOutput)
        content = root.create_window(0, 0, 128, 96, 0, X.CopyFromParent, X.InputOutput)
        app.sync()
        probe.sync()
        session.pump()
        self.assertIsNone(session.window)
        self.assertIn(helper.id, session._candidates)
        content.map()
        app.sync()
        probe.sync()
        session.pump()
        self.assertIsNotNone(session.window, session._attach_error)
        self.assertEqual(session.window.window.id, content.id)
        self.assertTrue(session.content_hash())
        self.assertFalse(session.failures)


if __name__ == '__main__':
    unittest.main()
