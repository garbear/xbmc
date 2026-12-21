# Copyright (C) 2026 Garrett Brown
# SPDX-License-Identifier: Apache-2.0

"""Show the TV survey grid on the active Train HUD for one measurement."""

import os

import xbmc
import xbmcgui


def locate() -> None:
    window: xbmcgui.Window = xbmcgui.Window(xbmcgui.getCurrentWindowId())
    if not window.getProperty("xmlfile").endswith("/TrainHUD.xml"):
        return
    marker: xbmcgui.ControlImage = xbmcgui.ControlImage(
        0, 0, 1920, 1080, os.path.join(os.path.dirname(__file__), "locate.png")
    )
    window.addControl(marker)
    try:
        xbmc.Monitor().waitForAbort(12)
    finally:
        window.removeControl(marker)


if __name__ == "__main__":
    locate()
