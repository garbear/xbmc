################################################################################
#
#  Copyright (C) 2026 Garrett Brown
#  This file is part of OASIS - https://github.com/eigendude/OASIS
#
#  SPDX-License-Identifier: Apache-2.0
#  See the file LICENSE.txt for more information
#
################################################################################

import json
from decimal import ROUND_HALF_UP
from decimal import Decimal
from uuid import uuid4

import xbmc  # pylint: disable=import-error
import xbmcgui  # pylint: disable=import-error


MACHINE_LIST = "Container(5160)"
READER_PROPERTY = "Oasis.AgentReader"
MAX_MARKS = 128


def format_ram(reading: str) -> str:
    amount, separator, unit = reading.partition(" ")
    if "." not in amount:
        return reading
    value = Decimal(amount)
    precision = Decimal("1") if unit == "GB" and value >= 10 else Decimal("0.1")
    rounded = value.quantize(precision, rounding=ROUND_HALF_UP)
    return f"{rounded:f}".removesuffix(".0") + separator + unit


def format_marks(raw: str) -> str:
    if not raw:
        return ""
    try:
        snapshot = json.loads(raw)
    except (ValueError, RecursionError):
        return ""
    active = snapshot.get("active") if isinstance(snapshot, dict) else None
    if not isinstance(active, list):
        return ""

    # The publisher orders runs oldest first. Show the newest at the left.
    marks = []
    for run in reversed(active[-MAX_MARKS:]):
        if not isinstance(run, dict) or not isinstance(run.get("emoji"), str):
            return ""
        marks.append(run["emoji"])
    if len(active) > MAX_MARKS:
        marks.append(f"+{len(active) - MAX_MARKS}")
    return " ".join(marks)


def codex_readings(raw: str) -> tuple[str, str]:
    try:
        codex = json.loads(raw)["codex"]
        kib, turns = codex["rss_kib"], codex["thinking"]
    except (ValueError, KeyError, TypeError, RecursionError):
        return "", ""
    if type(kib) is not int or type(turns) is not int or min(kib, turns) < 0:
        return "", ""
    mib = kib / 1024
    if mib >= 999.5:
        ram = format_ram(f"{mib / 1024:.2f} GB")
    else:
        ram = f"{mib:.0f} MB"
    unread = codex.get("unread", 0)
    if type(unread) is not int or unread < 0:
        unread = 0
    return " ".join(["🧠"] * turns + ["🤯"] * unread), ram


def run() -> None:
    window = xbmcgui.Window(xbmcgui.getCurrentWindowId())
    if not window.getProperty("xmlfile").endswith(("DoorHUD.xml", "DemoHUD.xml")):
        return

    # A skin reload starts a new reader for the same window.
    reader = uuid4().hex
    window.setProperty(READER_PROPERTY, reader)
    monitor = xbmc.Monitor()
    while window.getProperty(READER_PROPERTY) == reader:
        rows = xbmc.getInfoLabel(f"{MACHINE_LIST}.NumItems")
        for index in range(int(rows) if rows.isdecimal() else 0):
            item = f"{MACHINE_LIST}.ListItemAbsolute({index})"
            system = xbmc.getInfoLabel(f"{item}.Property(smarthome.system)")
            if system:
                raw = xbmc.getInfoLabel(f"{item}.Property(smarthome.agents.activity)")
                if system == "macbook":
                    marks, memory = codex_readings(raw)
                    window.setProperty("Machine.codex.AgentMarks", marks)
                    window.setProperty("Machine.codex.RAMDisplay", memory)
                marks = format_marks(raw)
                marks_key = f"Machine.{system}.AgentMarks"
                if window.getProperty(marks_key) != marks:
                    window.setProperty(marks_key, marks)
                ram_key = f"Machine.{system}.RAMDisplay"
                ram = format_ram(window.getProperty(f"Machine.{system}.RAMUsed"))
                if window.getProperty(ram_key) != ram:
                    window.setProperty(ram_key, ram)
        if monitor.waitForAbort(0.5):
            break


if __name__ == "__main__":
    run()
