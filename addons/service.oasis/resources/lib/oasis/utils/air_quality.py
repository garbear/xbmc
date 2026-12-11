################################################################################
#
#  Copyright (C) 2026 Garrett Brown
#  This file is part of OASIS - https://github.com/eigendude/OASIS
#
#  SPDX-License-Identifier: Apache-2.0
#  See the file LICENSE.txt for more information.
#
################################################################################

from bisect import bisect_left
from typing import Optional


# ScioSense ENS160 datasheet v1.3, tables 4–6. Colors are ordered from
# excellent (AQI-UBA 1) to unhealthy (AQI-UBA 5)
LEVEL_COLORS: tuple[str, ...] = (
    "FF89E0FF",
    "FF90EE90",
    "FFFFD700",
    "FFFFA500",
    "FFFF5050",
)

# Upper eCO₂ limits in ppm for the first four ventilation bands
ECO2_LIMITS_PPM: tuple[int, ...] = (600, 800, 1000, 1500)

# Upper TVOC limits from table 6, converted from ppm to ppb (1 ppm = 1000 ppb)
TVOC_LIMITS_PPB: tuple[int, ...] = (65, 220, 650, 2200)


def format_eco2(ppm: Optional[float]) -> tuple[str, str]:
    if ppm is None or not 400 <= ppm <= 65_000:
        return "", ""
    return f"{ppm:.0f} ppm", LEVEL_COLORS[bisect_left(ECO2_LIMITS_PPM, ppm)]


def format_tvoc(ppb: Optional[float]) -> tuple[str, str]:
    if ppb is None or not 0 <= ppb <= 65_000:
        return "", ""
    return f"{ppb:.0f} ppb", LEVEL_COLORS[bisect_left(TVOC_LIMITS_PPB, ppb)]


def format_aqi(index: Optional[float]) -> tuple[str, str]:
    if index is None or not 1 <= index <= len(LEVEL_COLORS) or int(index) != index:
        return "", ""
    level: int = int(index)
    return f"{level} / {len(LEVEL_COLORS)}", LEVEL_COLORS[level - 1]
