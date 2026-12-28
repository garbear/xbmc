# Copyright (C) 2026 Garrett Brown. SPDX-License-Identifier: Apache-2.0

import sys
import unittest
import xml.etree.ElementTree as ET
from pathlib import Path
from unittest.mock import Mock
from unittest.mock import patch


class DemoHUDTest(unittest.TestCase):
    def test_satellite_views_and_spaceship_order(self):
        gui = Mock()
        gui.ListItem.side_effect = lambda **kwargs: Mock()
        with patch.dict(
            sys.modules,
            {
                "xbmc": Mock(),
                "xbmcgui": gui,
                "oasis.utils.playlist_player": Mock(),
                "oasis.windows.door_hud": Mock(DoorHUD=object),
            },
        ):
            from oasis.windows import demo_hud as demo

        hud = demo.DemoHUD.__new__(demo.DemoHUD)
        hud._view = ""
        single, grid = Mock(), Mock()
        hud.getControl = {5600: single, 5601: grid}.__getitem__
        for action, topic in ((4, "image_raw"), (2, "annotated")):
            hud.onAction(Mock(getId=lambda: action))
            hud._select_view(hud._local_request[1])
            item = single.addItem.call_args.args[0]
            item.setProperty.assert_called_once_with(
                "smarthome.cameratopic", "/oasis/satellite/hd/" + topic
            )

        hud.onAction(Mock(getId=lambda: 3))
        hud._select_view(hud._local_request[1])
        items = grid.addItems.call_args.args[0]
        topics = [item.setProperty.call_args_list[0].args[1] for item in items]
        self.assertEqual(
            topics,
            [
                "/oasis/hallway/hd/annotated",
                "/oasis/falcon/hd/train_image",
                "/oasis/desk/hd/train_image",
                "/oasis/satellite/hd/annotated",
            ],
        )
        skin = Path(__file__).resolve().parents[1] / "resources/skins/default/1080i"
        single_view = ET.parse(skin / "CameraView1.xml")
        satellite = next(
            item
            for item in single_view.findall(".//content/item")
            if ",satellite)" in item.findtext("visible", "")
        )
        self.assertEqual(
            satellite.findtext("property[@name='smarthome.cameratopic']"), topics[3]
        )
        tree = ET.parse(skin / "CameraView4.xml")
        previews = [p.text for p in tree.findall(".//content/item/property")]
        self.assertEqual(previews[2], "/oasis/preview/satellite/hd/annotated")
        self.assertEqual(
            [p.split("/")[3] for p in previews],
            ["desk", "falcon", "satellite", "station"],
        )
        hud._select_view("grid_slam")
        items = grid.addItems.call_args.args[0]
        items[1].setProperty.assert_any_call("overlay", demo.SLAM_OVERLAY)
        items[2].setProperty.assert_called_once_with("smarthome.cameratopic", topics[2])
        items[3].setProperty.assert_called_once_with("smarthome.cameratopic", topics[3])
