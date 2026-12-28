################################################################################
#
#  Copyright (C) 2026 Garrett Brown
#  This file is part of OASIS - https://github.com/eigendude/OASIS
#
#  SPDX-License-Identifier: Apache-2.0
#  See the file LICENSE.txt for more information.
#
################################################################################

import os
import subprocess
from pathlib import Path
from time import monotonic

import xbmc  # pylint: disable=import-error
import xbmcgui  # pylint: disable=import-error

from oasis.utils.playlist_player import PlaylistPlayer


VIDEO_DIR = Path.home() / "Videos" / "ATV-4K-SDR"
FRAME_WATCH = Path(__file__).with_name("spaceship_frame_watch.py")
OFFLINE_SECONDS = 5.0
STARTUP_SECONDS = 30.0
OFFLINE_PROPERTY = "Oasis.CameraOffline"


class SpaceshipCameraView(xbmcgui.WindowXML):
    _closed = False

    def onAction(self, action: xbmcgui.Action) -> None:
        if action.getId() in (xbmcgui.ACTION_PREVIOUS_MENU, xbmcgui.ACTION_NAV_BACK):
            self._closed = True
        super().onAction(action)

    def doModal(self) -> None:
        self.show()
        player = xbmc.Player()
        monitor = xbmc.Monitor()
        home = xbmcgui.Window(10000)
        view = Path(self.getProperty("xmlfile")).name
        feed = (
            "preview/desk/hd/train_image"
            if view == "CameraView4.xml"
            else "hallway/preview/hd/image_color"
        )
        with subprocess.Popen(
            ["python3", str(FRAME_WATCH), feed], stdout=subprocess.PIPE
        ) as observer:
            assert observer.stdout is not None
            fd = observer.stdout.fileno()
            os.set_blocking(fd, False)
            deadline = monotonic() + STARTUP_SECONDS
            waiting_for_first_frame = True
            offline = False
            try:
                while not self._closed and not monitor.waitForAbort(0.25):
                    if self._closed:
                        break
                    try:
                        frames = os.read(fd, 4096)
                    except BlockingIOError:
                        frames = b""
                    now = monotonic()
                    if frames:
                        deadline = now + OFFLINE_SECONDS
                        if offline or waiting_for_first_frame:
                            self.clearProperty(OFFLINE_PROPERTY)
                            self._stop_apple_tv(player)
                        waiting_for_first_frame = False
                        offline = False
                    elif not offline and now >= deadline:
                        offline = True
                        self.setProperty(OFFLINE_PROPERTY, "true")
                        if not player.isPlayingVideo():
                            self._play_apple_tv()
            finally:
                observer.terminate()
                try:
                    observer.wait(timeout=2)
                except subprocess.TimeoutExpired:
                    observer.kill()
                if not home.getProperty("Oasis.MatrixActive"):
                    self._stop_apple_tv(player)

    @staticmethod
    def _play_apple_tv() -> None:
        extensions = set(xbmc.getSupportedMedia("video").lower().split("|"))
        playlist = xbmc.PlayList(xbmc.PLAYLIST_VIDEO)
        playlist.clear()
        for path in VIDEO_DIR.glob("*"):
            if (
                path.suffix.lower() in extensions
                and not path.name.startswith(".")
                and path.is_file()
            ):
                playlist.add(str(path))

        if playlist.size():
            playlist.shuffle()
            PlaylistPlayer.play_playlist(playlist)

    @staticmethod
    def _stop_apple_tv(player: xbmc.Player) -> None:
        if (
            player.isPlayingVideo()
            and Path(player.getPlayingFile()).parent == VIDEO_DIR
        ):
            player.stop()
