import tempfile
import types
import unittest
from pathlib import Path
import sys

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

from processors.drop_detector import process_email


class DropDetectorTest(unittest.TestCase):
    def test_allowed_domains_uses_delivery_recipient_before_visible_aliases(self) -> None:
        raw = (
            "From: GitHub <notifications@github.com>\n"
            "To: flow-control-automation@noreply.github.com\n"
            "Cc: ci_activity@noreply.github.com\n"
            "X-Original-To: mekatrol@wojcik.com.au\n"
            "Delivered-To: ai@wojcik.com.au\n"
            "Subject: Workflow run completed\n"
            "\n"
            "Done.\n"
        )

        with tempfile.TemporaryDirectory() as tmp_dir:
            email_path = Path(tmp_dir) / "github.eml"
            email_path.write_text(raw, encoding="utf-8")

            self.assertTrue(
                process_email(
                    email_path,
                    {
                        "allowed_domains": ["wojcik.com.au"],
                        "drop_rules": [],
                    },
                )
            )

    def test_allowed_domains_falls_back_to_visible_recipients(self) -> None:
        raw = (
            "From: sender@example.net\n"
            "To: outside@example.org\n"
            "Subject: Outside recipient\n"
            "\n"
            "Hello.\n"
        )

        with tempfile.TemporaryDirectory() as tmp_dir:
            email_path = Path(tmp_dir) / "outside.eml"
            email_path.write_text(raw, encoding="utf-8")
            context = {
                "allowed_domains": ["wojcik.com.au"],
                "drop_rules": [],
                "dropped_dir": Path(tmp_dir) / "dropped",
            }

            self.assertFalse(process_email(email_path, context))
            self.assertEqual(context["drop_reason"]["domains"], ["example.org"])


if __name__ == "__main__":
    unittest.main()
