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
from collections.abc import Callable
from typing import Optional
from typing import TypeAlias

import xbmc  # pylint: disable=import-error

from oasis.utils.air_quality import format_aqi
from oasis.utils.air_quality import format_eco2
from oasis.utils.air_quality import format_tvoc
from oasis.windows.battery_hud import BatteryHUD
from oasis.windows.door_machines import update_machine_readings


AirQualityFormatter: TypeAlias = Callable[[Optional[float]], tuple[str, str]]
AIR_QUALITY_READINGS: tuple[tuple[str, str, AirQualityFormatter], ...] = (
    ("AirLabECO2", "eco2_ppm", format_eco2),
    ("AirLabTVOC", "tvoc_ppb", format_tvoc),
    ("AirLabAQI", "air_quality_index", format_aqi),
)
AIRLAB_LABELS: tuple[tuple[str, str, str], ...] = (
    ("AirLabHumidity", "relative_humidity_percent", "{:.0f} %"),
    ("AirLabIRVoltage", "ir_volts", "{:.2f} V"),
)


class DoorHUD(BatteryHUD):
    def __init__(self, *args: object, airlab_system: str) -> None:
        """Select the SmartHome system that supplies the AirLab readings."""
        super().__init__(*args)
        self._airlab_source: str = f"SmartHome.System({airlab_system})"

    def _update_readings(self) -> None:
        super()._update_readings()
        update_machine_readings(self._set_reading, self.setProperty)

        window_property: str
        topic: str
        formatter: AirQualityFormatter
        value: str
        color: str
        for window_property, topic, formatter in AIR_QUALITY_READINGS:
            value, color = formatter(self._airlab_reading(topic))
            if value:
                self.setProperty(f"{window_property}Color", color)
            self._set_reading(window_property, value)

        pattern: str
        reading: Optional[float]
        for window_property, topic, pattern in AIRLAB_LABELS:
            reading = self._airlab_reading(topic)
            self._set_reading(
                window_property, pattern.format(reading) if reading is not None else ""
            )

        temperature_c: str = xbmc.getInfoLabel(self._airlab_label("temperature_degc"))
        self._set_reading("AirLabTemperature", _format_fahrenheit(temperature_c))

        pressure_pa: Optional[float] = self._airlab_reading("pressure_pa")

        # One kilopascal equals 1,000 pascals
        pressure: str = "" if pressure_pa is None else f"{pressure_pa / 1000:.1f} kPa"
        self._set_reading("AirLabPressure", pressure)

        allocated: Optional[float] = self._airlab_reading("mem_alloc_bytes")
        total: Optional[float] = self._airlab_reading("mem_total_bytes")
        ram: str = ""
        if total and allocated is not None and allocated <= total:
            ram = f"{100 * allocated / total:.0f} %"
        self._set_reading("PerseusRAM", ram)

    def _airlab_reading(self, topic: str) -> Optional[float]:
        return self._read_nonnegative(self._airlab_label(topic))

    def _airlab_label(self, topic: str) -> str:
        return f"{self._airlab_source}.Property({topic},float32,,2)"


def _format_fahrenheit(reading: str) -> str:
    try:
        celsius: float = float(reading)
    except ValueError:
        return ""
    if not math.isfinite(celsius):
        return ""

    # Each Celsius degree spans 9/5 Fahrenheit degrees, with 0 °C at 32 °F
    return f"{celsius * 9 / 5 + 32:.1f} °F"
