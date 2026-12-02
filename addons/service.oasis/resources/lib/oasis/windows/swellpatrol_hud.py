################################################################################
#
#  Copyright (C) 2023 Garrett Brown
#  This file is part of OASIS - https://github.com/eigendude/OASIS
#
#  SPDX-License-Identifier: Apache-2.0
#  See the file LICENSE.txt for more information.
#
################################################################################

import os
import random
from typing import List

import xbmc  # pylint: disable=import-error
import xbmcgui  # pylint: disable=import-error

from oasis.utils.playlist_player import PlaylistPlayer


# Get the current user's home directory and set the asset directory
HOME_DIR = os.path.expanduser("~")
ASSET_DIR = os.path.join(HOME_DIR, "Videos", "SwellPatrol")


class SwellPatrolHUD(xbmcgui.WindowXML):
    view_mode = "zoom"

    def onInit(self) -> None:
        """Service entry-point."""
        self._play()

    @classmethod
    def _play(cls) -> None:
        # Check if the asset directory exists
        if not os.path.exists(ASSET_DIR):
            xbmc.log(
                f"Asset directory does not exist: {ASSET_DIR}", level=xbmc.LOGERROR
            )
            return

        # Get assets
        assets: List[str] = []
        extensions: set[str] = set(xbmc.getSupportedMedia("video").lower().split("|"))
        for filename in os.listdir(ASSET_DIR):
            path: str = os.path.join(ASSET_DIR, filename)
            if (
                os.path.splitext(filename)[1].lower() in extensions
                and os.path.isfile(path)
            ):
                assets.append(path)
        if not assets:
            return

        playlist: xbmc.PlayList = xbmc.PlayList(xbmc.PLAYLIST_VIDEO)
        playlist.clear()

        # Add assets to playlist
        for asset in assets:
            list_item: xbmcgui.ListItem = xbmcgui.ListItem(os.path.basename(asset))
            video_info_tag = list_item.getVideoInfoTag()
            video_info_tag.setTitle(os.path.basename(asset))
            playlist.add(url=asset, listitem=list_item)

        playlist.shuffle()

        PlaylistPlayer.play_playlist(
            playlist,
            start_position=random.randrange(playlist.size()),
            view_mode=cls.view_mode,
        )
