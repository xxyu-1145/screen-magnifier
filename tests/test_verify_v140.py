import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from verify_v140 import parse_track_status


class TrackStatusParsingTests(unittest.TestCase):
    def test_parses_focus_counters_and_input_thread_from_current_status_format(self):
        status = (
            "[track=focus:-1600,-484 focus_thread=1 focus_hooks=3 focus_events=12 "
            "focus_samples=4 focus_scheduled=9 focus_timer_fired=6 input_thread=37740 "
            "ll_hook=0 peek_held=1 key_events=3 peek_presses=1 "
            "peek_poll_releases=0 peek_input_releases=1]"
        )

        sample = parse_track_status(status)

        self.assertIsNotNone(sample)
        self.assertEqual(sample.source, "focus")
        self.assertEqual((sample.x, sample.y), (-1600, -484))
        self.assertEqual(sample.focus_thread, 1)
        self.assertEqual(sample.focus_hooks, 3)
        self.assertEqual(sample.focus_events, 12)
        self.assertEqual(sample.focus_samples, 4)
        self.assertEqual(sample.focus_scheduled, 9)
        self.assertEqual(sample.focus_timer_fired, 6)
        self.assertEqual(sample.input_thread, 37740)
        self.assertFalse(sample.ll_hook)
        self.assertTrue(sample.peek_held)
        self.assertEqual(sample.key_events, 3)
        self.assertEqual(sample.peek_presses, 1)
        self.assertEqual(sample.peek_poll_releases, 0)
        self.assertEqual(sample.peek_input_releases, 1)


if __name__ == "__main__":
    unittest.main()
