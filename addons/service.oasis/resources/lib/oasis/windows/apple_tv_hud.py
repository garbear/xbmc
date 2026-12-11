################################################################################
#
#  Copyright (C) 2026 Garrett Brown
#  This file is part of OASIS - https://github.com/eigendude/OASIS
#
#  SPDX-License-Identifier: Apache-2.0
#  See the file LICENSE.txt for more information.
#
################################################################################

from pathlib import Path

import xbmc  # pylint: disable=import-error
import xbmcgui  # pylint: disable=import-error

from oasis.utils.playlist_player import MATRIX_RETURN
from oasis.utils.playlist_player import PlaylistPlayer


VIDEO_DIR = Path.home() / "Videos" / "ATV-4K-SDR"


class AppleTVHUD(xbmcgui.WindowXML):
    _playlist_loaded = False

    def onInit(self) -> None:
        if self._playlist_loaded or MATRIX_RETURN:
            return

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

        self._playlist_loaded = True
        if playlist.size():
            playlist.shuffle()
            PlaylistPlayer.play_playlist(playlist)
