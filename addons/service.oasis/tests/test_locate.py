# Copyright (C) 2026 Garrett Brown
# SPDX-License-Identifier: Apache-2.0

import runpy
import sys
import unittest
from pathlib import Path
from unittest.mock import Mock
from unittest.mock import patch


class LocateTest(unittest.TestCase):
    def run_script(self, window: Mock, abort: bool = False) -> None:
        gui: Mock = Mock()
        gui.Window.return_value = window
        kodi: Mock = Mock()
        if abort:
            kodi.Monitor.return_value.waitForAbort.side_effect = InterruptedError
        path: Path = Path(__file__).resolve().parents[1] / "resources/lib/locate.py"
        with patch.dict(sys.modules, {"xbmc": kodi, "xbmcgui": gui}):
            runpy.run_path(str(path), run_name="__main__")

    def test_other_hud(self) -> None:
        window: Mock = Mock()
        window.getProperty.return_value = "/DoorHUD.xml"
        self.run_script(window)
        window.addControl.assert_not_called()

    def test_remove_on_exit_and_interruption(self) -> None:
        for abort in (False, True):
            window: Mock = Mock()
            window.getProperty.return_value = "/TrainHUD.xml"
            if abort:
                with self.assertRaises(InterruptedError):
                    self.run_script(window, True)
            else:
                self.run_script(window)
            window.addControl.assert_called_once()
            window.removeControl.assert_called_once_with(
                window.addControl.call_args.args[0]
            )
