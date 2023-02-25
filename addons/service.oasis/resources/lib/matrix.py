"""Run Matrix Trails once, returning to the HUD and playback on dismissal."""

import json
from collections.abc import Callable
from time import monotonic
from typing import Any

import xbmc
import xbmcgui


MATRIX = "screensaver.matrixtrails"
ACTIVE = "Oasis.MatrixActive"
HUD = "service.oasis"


def rpc(method: str, **params: Any) -> Any:
    request = {"jsonrpc": "2.0", "id": 1, "method": method, "params": params}
    reply = json.loads(xbmc.executeJSONRPC(json.dumps(request)))
    if "error" in reply:
        raise RuntimeError(f"{method}: {reply['error']}")
    return reply["result"]


def wait_for(condition: Callable[[], bool], monitor: xbmc.Monitor) -> None:
    deadline = monotonic() + 8
    while not condition():
        if monotonic() >= deadline or monitor.waitForAbort(0.05):
            raise RuntimeError("Timed out waiting for Kodi to switch windows")


def hud_owner(window_id: int) -> str:
    return xbmc.getInfoLabel(f"Window({window_id}).Property(Addon.ID)")


def run() -> None:
    home = xbmcgui.Window(10000)
    if home.getProperty(ACTIVE):
        return
    addon = rpc("Addons.GetAddonDetails", addonid=MATRIX, properties=["enabled"])
    if not addon["addon"]["enabled"]:
        raise RuntimeError("Matrix Trails is disabled")

    monitor = xbmc.Monitor()
    restore_hud = False
    foreground = xbmcgui.getCurrentWindowId()
    hud_id = foreground
    paused_file = None
    settings = {}
    player = xbmc.Player()
    home.setProperty(ACTIVE, "true")
    try:
        if xbmc.getCondVisibility("System.ScreenSaverActive"):
            xbmc.executebuiltin("ResetScreenSaver")
            wait_for(
                lambda: not xbmc.getCondVisibility("System.ScreenSaverActive"), monitor
            )

        if player.isPlayingVideo() and not xbmc.getCondVisibility("Player.Paused"):
            filename = player.getPlayingFile()
            rpc("Player.PlayPause", playerid=1, play=False)
            paused_file = filename
            wait_for(lambda: xbmc.getCondVisibility("Player.Paused"), monitor)

        if hud_owner(foreground) != HUD:
            # A fullscreen player can cover a Python HUD that still owns cameras.
            hud_id = next((i for i in range(13000, 13100) if hud_owner(i) == HUD), 0)
        if hud_id:
            xbmc.executebuiltin(f"Action(Back,{hud_id})")
            wait_for(lambda: hud_owner(hud_id) != HUD, monitor)
            restore_hud = True

        try:
            for key, value in (
                ("screensaver.mode", MATRIX),
                ("screensaver.usedimonpause", False),
            ):
                previous = rpc("Settings.GetSettingValue", setting=key)["value"]
                if previous != value:
                    if not rpc("Settings.SetSettingValue", setting=key, value=value):
                        raise RuntimeError(f"Kodi rejected {key}")
                    settings[key] = previous
            rpc("GUI.ActivateScreenSaver")
            wait_for(
                lambda: xbmc.getCondVisibility("Window.IsVisible(screensaver)"), monitor
            )
        finally:
            for key, previous in reversed(settings.items()):
                rpc("Settings.SetSettingValue", setting=key, value=previous)

        while xbmc.getCondVisibility("System.ScreenSaverActive"):
            if monitor.waitForAbort(0.25):
                break
    finally:
        try:
            if not monitor.abortRequested():
                if restore_hud:
                    xbmc.executebuiltin("RunScript(service.oasis,matrix-return)")
                if (
                    paused_file is not None
                    and player.isPlayingVideo()
                    and player.getPlayingFile() == paused_file
                    and xbmc.getCondVisibility("Player.Paused")
                ):
                    rpc("Player.PlayPause", playerid=1, play=True)
                if restore_hud and foreground != hud_id:
                    wait_for(
                        lambda: hud_owner(xbmcgui.getCurrentWindowId()) == HUD, monitor
                    )
                    xbmc.executebuiltin(f"ActivateWindow({foreground})")
        finally:
            home.clearProperty(ACTIVE)


if __name__ == "__main__":
    run()
