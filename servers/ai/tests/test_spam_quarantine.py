import sys
import tempfile
import types
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "app"))
sys.modules.setdefault(
    "watchdog_logging",
    types.SimpleNamespace(
        log=types.SimpleNamespace(info=lambda *args, **kwargs: None),
        email_log=types.SimpleNamespace(
            debug=lambda *args, **kwargs: None,
            info=lambda *args, **kwargs: None,
            warning=lambda *args, **kwargs: None,
        )
    ),
)

import processors


def _write_email(path: Path) -> None:
    path.write_text(
        "From: sender@example.net\n"
        "To: recipient@example.com\n"
        "Subject: Spam test\n"
        "\n"
        "Hello.\n",
        encoding="utf-8",
    )


class SpamQuarantineTest(unittest.TestCase):
    def setUp(self) -> None:
        self._subprocessors = processors.SUBPROCESSORS

    def tearDown(self) -> None:
        processors.SUBPROCESSORS = self._subprocessors

    def test_detected_spam_moves_to_dropped_when_enabled(self) -> None:
        def mark_spam(_: Path, context: dict) -> bool:
            context["spam_detected"] = True
            context["spam_reason"] = "unit-test"
            return True

        processors.SUBPROCESSORS = (("spam detector", mark_spam),)

        with tempfile.TemporaryDirectory() as tmp_dir:
            root = Path(tmp_dir)
            source = root / "message.eml"
            processed = root / "processed"
            dropped = root / "dropped"
            _write_email(source)

            result = processors.process_email(
                source,
                processed,
                {"drop_spam": True, "dropped_dir": dropped},
            )

            self.assertEqual(result, dropped / "message.eml")
            self.assertTrue((dropped / "message.eml").exists())
            self.assertFalse((processed / "message.eml").exists())

    def test_resumed_dropped_email_skips_spam_quarantine(self) -> None:
        def mark_spam(_: Path, context: dict) -> bool:
            context["spam_detected"] = True
            return True

        processors.SUBPROCESSORS = (("spam detector", mark_spam),)

        with tempfile.TemporaryDirectory() as tmp_dir:
            root = Path(tmp_dir)
            source = root / "message.eml"
            processed = root / "processed"
            dropped = root / "dropped"
            _write_email(source)

            result = processors.process_email(
                source,
                processed,
                {
                    "drop_spam": True,
                    "dropped_dir": dropped,
                    "skip_spam_detector": True,
                },
            )

            self.assertEqual(result, processed / "message.eml")
            self.assertTrue((processed / "message.eml").exists())
            self.assertFalse((dropped / "message.eml").exists())

    def test_redirect_to_spam_destination_moves_to_dropped_when_enabled(self) -> None:
        from processors.redirection_detector import process_email as redirect_email

        processors.SUBPROCESSORS = (("redirection detector", redirect_email),)

        with tempfile.TemporaryDirectory() as tmp_dir:
            root = Path(tmp_dir)
            source = root / "message.eml"
            processed = root / "processed"
            dropped = root / "dropped"
            _write_email(source)

            result = processors.process_email(
                source,
                processed,
                {
                    "drop_spam": True,
                    "dropped_dir": dropped,
                    "redirects": {
                        "spam@example.com": [
                            {
                                "type": "exact",
                                "direction": "to",
                                "value": "recipient@example.com",
                            }
                        ]
                    },
                },
            )

            self.assertEqual(result, dropped / "message.eml")
            self.assertTrue((dropped / "message.eml").exists())
            self.assertFalse((processed / "message.eml").exists())


if __name__ == "__main__":
    unittest.main()
