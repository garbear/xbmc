################################################################################
#
#  Copyright (C) 2026 Garrett Brown
#  This file is part of OASIS - https://github.com/eigendude/OASIS
#
#  SPDX-License-Identifier: Apache-2.0
#  See the file LICENSE.txt for more information.
#
################################################################################

"""Signal each selected Hallway frame that reaches Spaceship's renderer."""

import sys
from contextlib import suppress

import rclpy
from builtin_interfaces.msg import Time
from rclpy.executors import ExternalShutdownException
from rclpy.qos import qos_profile_sensor_data


FRAME_ROOT = "/oasis/kodi_spaceship/camera_frames/oasis/hallway/preview/hd"


def on_frame(_stamp: Time) -> None:
    sys.stdout.buffer.write(b"+")
    sys.stdout.buffer.flush()


def main() -> None:
    # Kodi already has a ROS context. Keep the Python observer in its own process.
    with rclpy.init(args=[]), rclpy.create_node("spaceship_camera_watch") as node:
        topic = f"{FRAME_ROOT}/{sys.argv[1]}/h265"
        node.create_subscription(Time, topic, on_frame, qos_profile_sensor_data)
        with suppress(ExternalShutdownException):
            rclpy.spin(node)


if __name__ == "__main__":
    main()
