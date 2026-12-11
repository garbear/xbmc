################################################################################
#
#  Copyright (C) 2022 Garrett Brown
#  This file is part of OASIS - https://github.com/eigendude/OASIS
#
#  SPDX-License-Identifier: Apache-2.0
#  See the file LICENSE.txt for more information.
#
################################################################################

import json
import sys
from typing import Optional

import xbmc  # pylint: disable=import-error


MATRIX_RETURN = sys.argv[1:] == ["matrix-return"]


class _ViewModePlayer(xbmc.Player):
    def __init__(self, view_mode: str) -> None:
        super().__init__()
        self._view_mode = view_mode

    def onAVStarted(self) -> None:  # pylint: disable=invalid-name
        self._set_view_mode()

    def _set_view_mode(self) -> None:
        # We need a small sleep, otherwise the JSON-RPC call fails to set the
        # view mode. 1ms is enough on fast computers, but slower computers require
        # a larger delay, around 10ms. In any case, 100ms should be sufficient.
        xbmc.sleep(100)

        xbmc.executeJSONRPC(
            json.dumps(
                {
                    "jsonrpc": "2.0",
                    "method": "Player.SetViewMode",
                    "params": {"viewmode": self._view_mode},
                    "id": 1,
                }
            )
        )


class PlaylistPlayer:
    _player: Optional[_ViewModePlayer] = None

    @classmethod
    def play_playlist(
        cls, playlist: xbmc.PlayList, start_position: int = -1, view_mode: str = "zoom"
    ) -> None:
        cls._player = _ViewModePlayer(view_mode)
        cls._player.play(playlist, windowed=True, startpos=start_position)
        xbmc.executebuiltin("PlayerControl(RepeatAll)")
