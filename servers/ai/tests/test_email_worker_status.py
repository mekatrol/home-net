import os
import sys
import tempfile
import time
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
        ),
    ),
)
sys.modules.setdefault(
    "aiohttp",
    types.SimpleNamespace(web=types.SimpleNamespace(middleware=lambda handler: handler)),
)

from watchdog_models import EmailConfig, normalize_email_path
from watchdog_web import _build_email_worker_status


class EmailWorkerStatusTest(unittest.TestCase):
    def test_worker_status_counts_local_queues(self) -> None:
        with tempfile.TemporaryDirectory() as tmp_dir:
            cfg = EmailConfig(
                host="mail.example.com",
                username="user@example.com",
                password="secret",
                store_dir=tmp_dir,
                sent_retention_days=1,
                dropped_retention_days=1,
            )
            base_dir = Path(tmp_dir) / normalize_email_path(cfg.username)
            inbox_dir = base_dir / "inbox"
            processing_dir = base_dir / "processing"
            processed_dir = base_dir / "processed"
            sent_dir = base_dir / "sent"
            dropped_dir = base_dir / "dropped"
            for directory in (
                inbox_dir,
                processing_dir,
                processed_dir,
                sent_dir,
                dropped_dir,
            ):
                directory.mkdir(parents=True)

            (inbox_dir / "one.eml").write_text("", encoding="utf-8")
            (inbox_dir / "two.eml").write_text("", encoding="utf-8")
            (processing_dir / "queued.eml").write_text("", encoding="utf-8")
            (processing_dir / "active.eml.locked").write_text("", encoding="utf-8")
            (processed_dir / "ready.eml").write_text("", encoding="utf-8")

            old_sent = sent_dir / "old.eml"
            recent_sent = sent_dir / "recent.eml"
            old_dropped = dropped_dir / "old.eml"
            old_sent.write_text("", encoding="utf-8")
            recent_sent.write_text("", encoding="utf-8")
            old_dropped.write_text("", encoding="utf-8")
            old_timestamp = time.time() - 2 * 86400
            os.utime(old_sent, (old_timestamp, old_timestamp))
            os.utime(old_dropped, (old_timestamp, old_timestamp))

            orphan_metadata = base_dir / "processing" / "missing.eml.meta.json"
            orphan_metadata.write_text("{}", encoding="utf-8")

            statuses = {
                worker["id"]: worker
                for worker in _build_email_worker_status(cfg)
            }

            self.assertEqual(statuses["email_poller"]["pending"], 0)
            self.assertEqual(statuses["inbox_processor"]["pending"], 2)
            self.assertEqual(statuses["processing_processor"]["pending"], 1)
            self.assertEqual(statuses["processing_processor"]["processing"], 1)
            self.assertEqual(statuses["processed_sender"]["pending"], 1)
            self.assertEqual(statuses["sent_cleaner"]["pending"], 1)
            self.assertEqual(statuses["dropped_cleaner"]["pending"], 1)
            self.assertEqual(statuses["metadata_cleaner"]["pending"], 1)


if __name__ == "__main__":
    unittest.main()
