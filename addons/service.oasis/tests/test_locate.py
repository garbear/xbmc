# Copyright (C) 2026 Garrett Brown
# SPDX-License-Identifier: Apache-2.0

import runpy
import sys
import unittest
import xml.etree.ElementTree as ET
from pathlib import Path
from unittest.mock import Mock
from unittest.mock import call
from unittest.mock import patch


RESOURCES: Path = Path(__file__).resolve().parents[1] / "resources"
SCRIPT: Path = RESOURCES / "lib/locate.py"
GRID: str = str(SCRIPT.with_suffix(".png"))


class LocateTest(unittest.TestCase):
    def setUp(self) -> None:
        self.gui: Mock = Mock()
        self.kodi: Mock = Mock()
        self.window: Mock = self.gui.Window.return_value
        self.props: dict[str, str] = {
            "Addon.ID": "service.oasis",
            "xmlfile": "/TrainHUD.xml",
        }
        self.window.getProperty.side_effect = self.props.get

    def run_script(self, *args: str) -> None:
        with patch.dict(sys.modules, {"xbmc": self.kodi, "xbmcgui": self.gui}):
            with patch.object(sys, "argv", [str(SCRIPT), *args]):
                runpy.run_path(str(SCRIPT), run_name="__main__")

    def test_auto_grid_is_last_and_expires(self) -> None:
        root: ET.Element = ET.parse(
            RESOURCES / "skins/default/1080i/TrainHUD.xml"
        ).getroot()
        control: ET.Element = root.findall("./controls/*")[-1]
        self.assertEqual(control.get("type"), "image")
        self.assertEqual(control.findtext("aspectratio"), "stretch")
        self.assertTrue(str(control.findtext("texture")).endswith("/lib/locate.png"))
        self.assertIn(
            "Property(tv_calibration,bool,,2)", str(control.findtext("visible"))
        )

    def test_implicit_grid_only_on_train(self) -> None:
        self.props["xmlfile"] = "/DoorHUD.xml"
        self.run_script()
        self.props["Addon.ID"] = "other"
        self.run_script("full")
        self.window.addControl.assert_not_called()

    def test_remove_on_exit_and_interruption(self) -> None:
        for abort in (False, True):
            with self.subTest(abort=abort):
                self.window.reset_mock()
                if abort:
                    self.kodi.Monitor.return_value.waitForAbort.side_effect = (
                        InterruptedError
                    )
                    with self.assertRaises(InterruptedError):
                        self.run_script()
                else:
                    self.run_script()
                self.window.addControl.assert_called_once()
                self.window.removeControl.assert_called_once_with(
                    self.window.addControl.call_args.args[0]
                )
                self.window.clearProperty.assert_called_once_with("Oasis.Calibrating")

    def test_different_images_and_unequal_monitors(self) -> None:
        self.props["xmlfile"] = "/DoorHUD.xml"
        other: str = "/tmp/pattern.png"
        with patch("os.path.isfile", return_value=True):
            self.run_script("columns:823", "7", GRID, other)
        self.assertEqual(
            self.gui.ControlImage.call_args_list,
            [
                call(0, 0, 1920, 1080, GRID, 0, "FF000000"),
                call(0, 0, 823, 1080, GRID),
                call(823, 0, 1097, 1080, other),
            ],
        )
        self.kodi.Monitor.return_value.waitForAbort.assert_called_once_with(7)
        self.assertEqual(self.window.removeControl.call_count, 3)

    def test_stacked_repeat_and_partial_failure(self) -> None:
        self.window.addControl.side_effect = [None, RuntimeError]
        with self.assertRaises(RuntimeError):
            self.run_script("rows", "2")
        self.assertEqual(
            self.gui.ControlImage.call_args_list,
            [call(0, 0, 1920, 540, GRID), call(0, 540, 1920, 540, GRID)],
        )
        self.window.removeControl.assert_called_once()
        self.window.clearProperty.assert_called_once()

    def test_reject_bad_arguments_before_drawing(self) -> None:
        for args in (("columns:1920",), ("full", "121"), ("rows", "5", "missing")):
            with self.assertRaises(ValueError):
                self.run_script(*args)
        self.window.addControl.assert_not_called()
