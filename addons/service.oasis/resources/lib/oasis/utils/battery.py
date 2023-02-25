################################################################################
#
#  Copyright (C) 2026 Garrett Brown
#  This file is part of OASIS - https://github.com/eigendude/OASIS
#
#  SPDX-License-Identifier: Apache-2.0
#  See the file LICENSE.txt for more information.
#
################################################################################

from typing import Optional


def battery_color(state: str, percent: Optional[float]) -> str:
    """Return the HUD text color for a battery's state and charge."""
    if state in ("charging", "full"):
        return "FF85DF9C"
    if state != "discharging" or percent is None or not 0 <= percent <= 100:
        return "FFFFFFFF"
    if percent > 50:
        return "FFFFC080"
    if percent > 25:
        return "FFFFAA42"
    if percent > 10:
        return "FFFF7038"
    return "FFFF5050"
