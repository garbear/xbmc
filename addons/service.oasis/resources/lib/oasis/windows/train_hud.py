################################################################################
#
#  Copyright (C) 2026 Garrett Brown
#  This file is part of OASIS - https://github.com/eigendude/OASIS
#
#  SPDX-License-Identifier: Apache-2.0
#  See the file LICENSE.txt for more information.
#
################################################################################

from threading import Event
from threading import Thread

import xbmc  # pylint: disable=import-error

from oasis.utils.battery import battery_color
from oasis.windows.swellpatrol_hud import SwellPatrolHUD


class TrainHUD(SwellPatrolHUD):
    def __init__(self, *args: object, controller_system: str) -> None:
        """Select the SmartHome system that supplies the controller readings."""
        super().__init__(*args)
        self.controller_system: str = controller_system

    def doModal(self) -> None:
        stopped: Event = Event()
        worker: Thread = Thread(target=self._poll_controller, args=(stopped,))
        worker.start()
        try:
            super().doModal()
        finally:
            stopped.set()
            worker.join()

    def _poll_controller(self, stopped: Event) -> None:
        monitor: xbmc.Monitor = xbmc.Monitor()
        system: str = f"SmartHome.System({self.controller_system})"
        while not stopped.is_set() and not monitor.abortRequested():
            battery: str = xbmc.getInfoLabel(f"{system}.ControllerBattery")
            state: str = xbmc.getInfoLabel(f"{system}.ControllerBatteryState")
            self.setProperty("ControllerBattery", battery)
            self.setProperty("ControllerBatteryState", state)
            level: str = battery.removesuffix("%").strip()
            self.setProperty(
                "ControllerBatteryColor",
                battery_color(state, int(level) if level.isdecimal() else None),
            )
            stopped.wait(0.25)
