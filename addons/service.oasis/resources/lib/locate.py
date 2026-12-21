# Copyright (C) 2026 Garrett Brown
# SPDX-License-Identifier: Apache-2.0

"""Put one or two temporary patterns above the active OASIS HUD."""

import os
import sys

import xbmc
import xbmcgui


GRID: str = os.path.join(os.path.dirname(__file__), "locate.png")
ACTIVE: str = "Oasis.Calibrating"
Rect = tuple[int, int, int, int]


def panels(layout: str) -> list[Rect]:
    """Split the HUD's 1920 by 1080 design canvas at the monitor seam."""
    if layout == "full":
        return [(0, 0, 1920, 1080)]
    axis, _, value = layout.partition(":")
    seam: int = int(value) if value else (960 if axis == "columns" else 540)
    if axis == "columns" and 0 < seam < 1920:
        return [(0, 0, seam, 1080), (seam, 0, 1920 - seam, 1080)]
    if axis == "rows" and 0 < seam < 1080:
        return [(0, 0, 1920, seam), (0, seam, 1920, 1080 - seam)]
    raise ValueError("Expected full, columns[:x] or rows[:y]")


def locate(args: list[str]) -> None:
    window: xbmcgui.Window = xbmcgui.Window(xbmcgui.getCurrentWindowId())
    if window.getProperty("Addon.ID") != "service.oasis" or window.getProperty(ACTIVE):
        return
    if not args and not window.getProperty("xmlfile").endswith("/TrainHUD.xml"):
        return
    areas: list[Rect] = panels(args[0] if args else "full")
    seconds: int = int(args[1]) if len(args) > 1 else 12
    images: list[str] = args[2:] or [GRID]
    if not 1 <= seconds <= 120 or len(images) > len(areas):
        raise ValueError("Expected 1–120 seconds and at most one image per panel")
    if not all(os.path.isabs(p) and os.path.isfile(p) for p in images):
        raise ValueError("Patterns must be absolute local image paths")

    controls: list[xbmcgui.ControlImage] = []
    window.setProperty(ACTIVE, "true")
    try:
        # Black out the HUD behind transparent parts of user images.
        if args[2:]:
            backing: xbmcgui.ControlImage = xbmcgui.ControlImage(
                0, 0, 1920, 1080, GRID, 0, "FF000000"
            )
            window.addControl(backing)
            controls.append(backing)
        for index, area in enumerate(areas):
            path: str = images[index % len(images)]
            control: xbmcgui.ControlImage = xbmcgui.ControlImage(*area, path)
            window.addControl(control)
            controls.append(control)
        xbmc.Monitor().waitForAbort(seconds)
    finally:
        try:
            for control in reversed(controls):
                window.removeControl(control)
        finally:
            window.clearProperty(ACTIVE)


if __name__ == "__main__":
    locate(sys.argv[1:])
