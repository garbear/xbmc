################################################################################
#
#  Copyright (C) 2023 Garrett Brown
#  This file is part of OASIS - https://github.com/eigendude/OASIS
#
#  SPDX-License-Identifier: Apache-2.0
#  See the file LICENSE.txt for more information.
#
################################################################################

import random
from pathlib import Path

import xbmc  # pylint: disable=import-error
import xbmcgui  # pylint: disable=import-error

from oasis.utils.playlist_player import MATRIX_RETURN
from oasis.utils.playlist_player import PlaylistPlayer


class SwellPatrolHUD(xbmcgui.WindowXML):
    asset_dir = Path.home() / "Videos" / "SwellPatrol"
    asset_glob = "*"
    view_mode = "zoom"

    def onInit(self) -> None:
        """Service entry-point."""
        if not MATRIX_RETURN:
            self._play()

    @classmethod
    def _play(cls) -> None:
        # Check if the asset directory exists
        if not cls.asset_dir.is_dir():
            xbmc.log(
                f"Asset directory does not exist: {cls.asset_dir}", level=xbmc.LOGERROR
            )
            return

        # Get assets
        extensions: set[str] = set(xbmc.getSupportedMedia("video").lower().split("|"))
        extensions.discard("")
        assets = [
            path
            for path in cls.asset_dir.glob(cls.asset_glob)
            if path.suffix.lower() in extensions and path.is_file()
        ]
        if not assets:
            return

        playlist: xbmc.PlayList = xbmc.PlayList(xbmc.PLAYLIST_VIDEO)
        playlist.clear()

        # Add assets to playlist
        for asset in assets:
            list_item: xbmcgui.ListItem = xbmcgui.ListItem(asset.name)
            video_info_tag = list_item.getVideoInfoTag()
            video_info_tag.setTitle(asset.name)
            playlist.add(url=str(asset), listitem=list_item)

        playlist.shuffle()

        PlaylistPlayer.play_playlist(
            playlist,
            start_position=random.randrange(playlist.size()),
            view_mode=cls.view_mode,
        )
