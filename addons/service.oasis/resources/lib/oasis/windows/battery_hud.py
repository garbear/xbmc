################################################################################
#
#  Copyright (C) 2026 Garrett Brown
#  This file is part of OASIS - https://github.com/eigendude/OASIS
#
#  SPDX-License-Identifier: Apache-2.0
#  See the file LICENSE.txt for more information.
#
################################################################################

import math
from threading import Event
from threading import Thread
from typing import Optional

import xbmc  # pylint: disable=import-error

from oasis.utils.battery import battery_color
from oasis.windows.swellpatrol_hud import SwellPatrolHUD


UPS_SYSTEMS: tuple[str, ...] = ("homeassistant", "door", "hallway", "oceanplatform")


class BatteryHUD(SwellPatrolHUD):
    def __init__(self, *args: object) -> None:
        """Track the last sample delivered to each reading on this window."""
        super().__init__(*args)
        self._readings: dict[str, str] = {}

    def doModal(self) -> None:
        stopped: Event = Event()
        worker: Thread = Thread(target=self._poll_readings, args=(stopped,))
        worker.start()
        try:
            super().doModal()
        finally:
            stopped.set()
            worker.join()

    def _poll_readings(self, stopped: Event) -> None:
        monitor: xbmc.Monitor = xbmc.Monitor()
        while not stopped.is_set() and not monitor.abortRequested():
            self._update_readings()
            stopped.wait(0.25)

    def _update_readings(self) -> None:
        charges: list[float] = []
        loads: list[float] = []
        system: str
        for system in UPS_SYSTEMS:
            source: str = f"SmartHome.System({system})"
            charge: Optional[float] = None
            load: Optional[float] = None
            runtime: str = ""
            if xbmc.getCondVisibility(f"{source}.IsActive(2,ups)"):
                charge = self._read_nonnegative(f"{source}.BatteryCharge", "%")
                load = self._read_nonnegative(f"{source}.BatteryLoad", "W")
                runtime = xbmc.getInfoLabel(f"{source}.UPSRuntime")
                if charge is not None and charge > 100:
                    charge = None

            if charge is not None:
                charges.append(charge)
                state: str = _ups_state(
                    xbmc.getInfoLabel(f"{source}.UPSStatus"), charge
                )
                self.setProperty(
                    f"UPSBatteryColor.{system}", battery_color(state, charge)
                )
            if load is not None:
                loads.append(load)

            self._set_reading(
                f"UPS.{system}.Charge", f"{charge:.0f} %" if charge is not None else ""
            )
            self._set_reading(
                f"UPS.{system}.Load", f"{load:.0f} W" if load is not None else ""
            )
            self._set_reading(f"UPS.{system}.Runtime", runtime)

        self._set_reading(
            "TotalUPSCharge",
            f"{math.floor(sum(charges) / len(charges) + 0.5)} %" if charges else "",
        )
        self._set_reading(
            "TotalUPSLoad", f"{math.floor(sum(loads) + 0.5)} W" if loads else ""
        )

    def _set_reading(self, name: str, value: str) -> None:
        """Keep the last text drawable while its visibility fades out."""
        previous: str = self._readings.get(name, "")
        if value == previous:
            return

        if value:
            self.setProperty(name, value)
        if bool(value) != bool(previous):
            self.setProperty(f"{name}Active", "true" if value else "")
        self._readings[name] = value

    @staticmethod
    def _read_nonnegative(label: str, unit: str = "") -> Optional[float]:
        text: str = xbmc.getInfoLabel(label).strip().removesuffix(unit)
        try:
            value: float = float(text)
        except ValueError:
            return None
        return value if math.isfinite(value) and value >= 0 else None


def _ups_state(status: str, percent: Optional[float]) -> str:
    flags: set[str] = set(status.upper().replace("-", "_").split())
    if flags & {"CHRG", "CHARGING"}:
        return "charging"
    if flags & {"OB", "ON_BATTERY", "DISCHRG", "DISCHARGING"}:
        return "discharging"
    if flags & {"OL", "ON_LINE"} and percent == 100:
        return "full"
    return ""
