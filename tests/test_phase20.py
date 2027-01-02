import unittest

from tools.verify_phase20 import reconcile


class Phase20Receipt(unittest.TestCase):
    def setUp(self):
        self.revision = "1" * 40
        self.cases = [dict(target="esp32s3", variant="f4r0", case="minimal"),
                      dict(target="esp32p4", variant="f16r0-rev3", case="guition-bringup-rev3")]
        self.jobs = [dict(id=i, name=name, head_sha=self.revision, status="completed", conclusion="success")
                     for i, name in enumerate(["Board and composition validation",
                                               "firmware / Build (esp32s3 / f4r0 / minimal)",
                                               "firmware-overflow / Build (esp32p4 / f16r0-rev3 / guition-bringup-rev3)"], 1)]

    def test_complete(self):
        result = reconcile(self.jobs[::-1], self.revision, self.cases)
        self.assertEqual(result["builds"], {"esp32s3": 1, "esp32p4": 1})

    def test_incomplete_or_stale(self):
        with self.assertRaises(ValueError):
            reconcile(self.jobs[:-1], self.revision, self.cases)
        for change in (dict(run_id=2), dict(run_attempt=2), dict(id=2), dict(head_sha="2" * 40), dict(status="queued"),
                       dict(conclusion="skipped"), dict(conclusion="failure"),
                       dict(name=self.jobs[1]["name"]), dict(name=self.jobs[0]["name"])):
            with self.subTest(change=change), self.assertRaises(ValueError):
                reconcile(self.jobs[:-1] + [dict(self.jobs[-1], **change)], self.revision, self.cases)
