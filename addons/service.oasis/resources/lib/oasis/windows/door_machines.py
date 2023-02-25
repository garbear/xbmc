################################################################################
#
#  Copyright (C) 2026 Garrett Brown
#  This file is part of OASIS - https://github.com/eigendude/OASIS
#
#  SPDX-License-Identifier: Apache-2.0
#  See the file LICENSE.txt for more information.
#
################################################################################

from collections.abc import Callable

import xbmc  # pylint: disable=import-error


# The static machine list in Includes_DoorHUD.xml supplies the system names
_MACHINE_LIST: str = "Container(5160)"
_MACHINE_FIELDS: tuple[str, ...] = ("CPUUtilization", "CPUTemperature", "RAMUsed")


def update_machine_readings(
    set_reading: Callable[[str, str], None], set_property: Callable[[str, str], None]
) -> None:
    """Keep each displayed reading available while its visibility fades."""
    count: str = xbmc.getInfoLabel(f"{_MACHINE_LIST}.NumItems")
    if not count.isdecimal():
        return

    index: int
    field: str
    for index in range(int(count)):
        system: str = xbmc.getInfoLabel(
            f"{_MACHINE_LIST}.ListItemAbsolute({index}).Property(smarthome.system)"
        )
        if not system:
            continue
        source: str = f"SmartHome.System({system})"
        active: bool = xbmc.getCondVisibility(f"{source}.IsActive(2,telemetry)")
        for field in _MACHINE_FIELDS:
            value: str = xbmc.getInfoLabel(f"{source}.{field}") if active else ""
            if field == "CPUTemperature" and value:
                state: str = xbmc.getInfoLabel(f"{source}.CPUThermalState(advisory)")
                if state not in ("NORMAL", "WARM", "HOT", "CRITICAL"):
                    state = "UNKNOWN"
                set_property(f"Machine.{system}.TemperatureState", state)
            set_reading(f"Machine.{system}.{field}", value)
