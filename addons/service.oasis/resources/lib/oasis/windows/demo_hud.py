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
from time import monotonic_ns

import xbmc  # pylint: disable=import-error
import xbmcgui  # pylint: disable=import-error

from oasis.utils.playlist_player import MATRIX_RETURN
from oasis.windows.door_hud import DoorHUD


SINGLE_PANEL = 5600
GRID_PANEL = 5601
ARROW_VIEWS = {1: "video", 2: "pose", 3: "grid", 4: "single"}
SATELLITE_CAMERA = "/oasis/satellite/hd/image_raw"
SATELLITE_POSE = "/oasis/satellite/hd/pose_image"
DESK_POSE = "/oasis/desk/hd/pose_image"
FALCON_TAGS = "/oasis/falcon/hd/apriltags_image"
GRID_TOPICS = (
    DESK_POSE,
    FALCON_TAGS,
    SATELLITE_POSE,
    "/oasis/station/sd/checkerboard_image",
)
SLAM_OVERLAY = "/oasis/falcon/hd/slam_map_image"


class DemoHUD(DoorHUD):
    asset_dir = Path.home() / "Desktop" / "_PUBLISH" / "cinematic.earth" / "Meditation"
    asset_glob = "**/*"

    def __init__(self, *args: object, airlab_system: str) -> None:
        """Start each window with a fresh selection from the local input paths."""
        super().__init__(*args, airlab_system=airlab_system)
        self._local_request: tuple[int, str] = (0, "video")
        self._applied: int = 0
        self._view: str = ""

    def onInit(self) -> None:
        self._local_request = (monotonic_ns(), "video")
        if MATRIX_RETURN:
            return
        player = xbmc.Player()
        if not player.isPlayingVideo() or not Path(
            player.getPlayingFile()
        ).is_relative_to(self.asset_dir):
            xbmc.PlayList(xbmc.PLAYLIST_VIDEO).clear()
            super().onInit()

    def onAction(self, action: xbmcgui.Action) -> None:
        view = ARROW_VIEWS.get(action.getId())
        if view is None:
            super().onAction(action)
        else:
            self._local_request = (monotonic_ns(), view)

    def _update_readings(self) -> None:
        super()._update_readings()
        stamp, view = self._local_request
        if not stamp:
            return
        # Both input paths use the MacBook's monotonic clock. A retained D-pad
        # selection from before this window opened must not start its cameras.
        request = xbmc.getInfoLabel(
            "SmartHome.System(macbook).Property(demo_view_request,string)"
        )
        remote_stamp, _, remote_view = request.partition(" ")
        if remote_stamp.isdecimal() and int(remote_stamp) > stamp:
            stamp, view = int(remote_stamp), remote_view
        if stamp > self._applied:
            self._select_view(view)
            self._applied = stamp

    def _select_view(self, view: str) -> None:
        if view == self._view:
            return
        single = self.getControl(SINGLE_PANEL)
        grid = self.getControl(GRID_PANEL)
        single.reset()
        grid.reset()
        if view in ("single", "pose"):
            topic = SATELLITE_CAMERA if view == "single" else SATELLITE_POSE
            single.addItem(self._camera_item(topic))
        elif view in ("grid", "grid_slam"):
            items = [self._camera_item(topic) for topic in GRID_TOPICS]
            if view == "grid_slam":
                items[GRID_TOPICS.index(FALCON_TAGS)].setProperty(
                    "overlay", SLAM_OVERLAY
                )
            grid.addItems(items)
        self._view = view

    @staticmethod
    def _camera_item(topic: str) -> xbmcgui.ListItem:
        item = xbmcgui.ListItem(offscreen=True)
        item.setProperty("smarthome.cameratopic", topic)
        if topic == DESK_POSE:
            item.setProperty("mirror", "true")
        return item
