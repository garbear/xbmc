import importlib.util
import json
import sys
import unittest
from pathlib import Path
from unittest.mock import Mock
from unittest.mock import patch


path = Path(__file__).resolve().parents[1] / "resources/lib/door_agents.py"
spec = importlib.util.spec_from_file_location("door_agents", path)
assert spec is not None and spec.loader is not None
hud = importlib.util.module_from_spec(spec)
with patch.dict(sys.modules, {"xbmc": Mock(), "xbmcgui": Mock()}):
    spec.loader.exec_module(hud)


class ActivityTest(unittest.TestCase):
    def test_newest_first_and_completed_run_disappears(self):
        first = {"emoji": "🧑‍💻"}
        second = {"emoji": "📷"}
        third = {"emoji": "✅"}
        for active, marks in (
            ([first, second, third], "✅ 📷 🧑‍💻"),
            ([first, third], "✅ 🧑‍💻"),
            ([], ""),
        ):
            self.assertEqual(hud.format_marks(json.dumps({"active": active})), marks)

    def test_missing_or_invalid_activity_clears_marks(self):
        for raw in ("", "{}", "{", '{"active":[null]}'):
            self.assertEqual(hud.format_marks(raw), "")

    def test_large_snapshot_keeps_newest_marks(self):
        active = [{"emoji": "A"}, {"emoji": "B"}, {"emoji": "C"}, {"emoji": "D"}]
        with patch.object(hud, "MAX_MARKS", 2):
            self.assertEqual(hud.format_marks(json.dumps({"active": active})), "D C +2")

    def test_ram_rounds_to_whole_gigabytes_from_ten(self):
        self.assertEqual(hud.format_ram("9.45 GB"), "9.5 GB")
        self.assertEqual(hud.format_ram("10.4 GB"), "10 GB")
        self.assertEqual(hud.format_ram("13.5 GB"), "14 GB")
        self.assertEqual(hud.format_ram("15.5 MB"), "15.5 MB")

    def test_codex_row_shows_all_turns_and_aggregate_ram(self):
        raw = json.dumps({"codex": {"rss_kib": 1536 * 1024, "thinking": 3, "unread": 2}})
        self.assertEqual(hud.codex_readings(raw), ("🧠 🧠 🧠 🤯 🤯", "1.5 GB"))
        mb = json.dumps({"codex": {"rss_kib": 544870, "thinking": 1}})
        self.assertEqual(hud.codex_readings(mb), ("🧠", "532 MB"))
        idle = json.dumps({"codex": {"rss_kib": 0, "thinking": 0}})
        self.assertEqual(hud.codex_readings(idle), ("", "0 MB"))
        self.assertEqual(hud.codex_readings("{}"), ("", ""))
