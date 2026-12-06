import _test_profile  # noqa: F401 -- isolate APPDATA before importing harnesses

import unittest
from pathlib import Path
from unittest.mock import patch

import verify_closeout as h


class CloseoutScreenshotTests(unittest.TestCase):
    def test_screenshot_refuses_unverified_foreground_before_capturing_pixels(self):
        # Removing the foreground guard must fail this contract. Native capture
        # boundaries are mocked so the unit test never captures the desktop.
        with patch.object(h, 'activate_settings', return_value=False, create=True), \
             patch.object(h.u, 'SetForegroundWindow', return_value=False), \
             patch.object(h, 'rect', return_value=(10, 20, 110, 120)), \
             patch.object(h.u, 'GetSystemMetrics', return_value=0), \
             patch.object(h.time, 'sleep'), \
             patch('PIL.ImageGrab.grab') as capture:
            with self.assertRaisesRegex(AssertionError, 'foreground'):
                h.screenshot(123, Path('unused-closeout-screenshot.png'))
            capture.assert_not_called()


if __name__ == '__main__':
    unittest.main()
