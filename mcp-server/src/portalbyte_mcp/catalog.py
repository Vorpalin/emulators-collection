"""Static metadata for emulator systems supported by PortalByte.

This catalogue mirrors ``web/src/emulator/systems.ts``. ``tests/test_catalog.py``
fails when the two drift apart (system ids, frame rates, extensions, actions and
their labels), so update both files together.
"""

from copy import deepcopy
from typing import TypedDict


class SystemInfo(TypedDict):
    id: str
    name: str
    description: str
    frame_rate_hz: float
    extensions: list[str]
    actions: list[str]
    action_labels: dict[str, str]


def _labels(*pairs: tuple[str, str]) -> dict[str, str]:
    return dict(pairs)


_HEX_ACTIONS = list("0123456789ABCDEF")

_SYSTEMS: tuple[SystemInfo, ...] = (
    {
        "id": "chip8",
        "name": "CHIP-8",
        "description": (
            "CHIP-8 virtual machine with a 16-key hexadecimal keypad and a 64x32 "
            "monochrome display."
        ),
        "frame_rate_hz": 60.0,
        "extensions": [".ch8"],
        "actions": _HEX_ACTIONS,
        "action_labels": {key: key for key in _HEX_ACTIONS},
    },
    {
        "id": "atari2600",
        "name": "Atari 2600",
        "description": "Atari 2600 console with a single-button joystick and console switches.",
        "frame_rate_hz": 59.92,
        "extensions": [".a26", ".bin"],
        "actions": ["RIGHT", "LEFT", "DOWN", "UP", "FIRE", "RESET", "SELECT"],
        "action_labels": _labels(
            ("RIGHT", "Right"),
            ("LEFT", "Left"),
            ("DOWN", "Down"),
            ("UP", "Up"),
            ("FIRE", "Fire"),
            ("RESET", "Reset"),
            ("SELECT", "Select"),
        ),
    },
    {
        "id": "gameboy",
        "name": "Game Boy",
        "description": "Nintendo Game Boy (Game Boy Color ROMs included) with a 160x144 screen.",
        "frame_rate_hz": 59.7275,
        "extensions": [".gb", ".gbc"],
        "actions": ["RIGHT", "LEFT", "UP", "DOWN", "A", "B", "SELECT", "START"],
        "action_labels": _labels(
            ("RIGHT", "Right"),
            ("LEFT", "Left"),
            ("UP", "Up"),
            ("DOWN", "Down"),
            ("A", "A"),
            ("B", "B"),
            ("SELECT", "Select"),
            ("START", "Start"),
        ),
    },
    {
        "id": "nes",
        "name": "NES",
        "description": "Nintendo Entertainment System with a 256x240 picture and 8:7 pixels.",
        "frame_rate_hz": 60.0988,
        "extensions": [".nes"],
        "actions": ["RIGHT", "LEFT", "UP", "DOWN", "A", "B", "SELECT", "START"],
        "action_labels": _labels(
            ("RIGHT", "Right"),
            ("LEFT", "Left"),
            ("UP", "Up"),
            ("DOWN", "Down"),
            ("A", "A"),
            ("B", "B"),
            ("SELECT", "Select"),
            ("START", "Start"),
        ),
    },
    {
        "id": "mastersystem",
        "name": "Master System",
        "description": (
            "Sega Master System with two action buttons. The START action is the "
            "console's Pause button."
        ),
        "frame_rate_hz": 59.92,
        "extensions": [".sms"],
        "actions": ["RIGHT", "LEFT", "UP", "DOWN", "A", "B", "START"],
        "action_labels": _labels(
            ("RIGHT", "Right"),
            ("LEFT", "Left"),
            ("UP", "Up"),
            ("DOWN", "Down"),
            ("A", "Button 1"),
            ("B", "Button 2"),
            ("START", "Pause"),
        ),
    },
    {
        "id": "megadrive",
        "name": "Sega Mega Drive",
        "description": "Sega Mega Drive / Genesis with a six-button pad (A, B, C, X, Y, Z, MODE).",
        "frame_rate_hz": 59.92,
        "extensions": [".md", ".gen", ".bin", ".smd"],
        "actions": [
            "RIGHT",
            "LEFT",
            "UP",
            "DOWN",
            "A",
            "B",
            "C",
            "START",
            "X",
            "Y",
            "Z",
            "MODE",
        ],
        "action_labels": _labels(
            ("RIGHT", "Right"),
            ("LEFT", "Left"),
            ("UP", "Up"),
            ("DOWN", "Down"),
            ("A", "A"),
            ("B", "B"),
            ("C", "C"),
            ("START", "Start"),
            ("X", "X"),
            ("Y", "Y"),
            ("Z", "Z"),
            ("MODE", "Mode"),
        ),
    },
    {
        "id": "gamegear",
        "name": "Game Gear",
        "description": "Sega Game Gear handheld with a 160x144 visible screen.",
        "frame_rate_hz": 59.92,
        "extensions": [".gg"],
        "actions": ["RIGHT", "LEFT", "UP", "DOWN", "A", "B", "START"],
        "action_labels": _labels(
            ("RIGHT", "Right"),
            ("LEFT", "Left"),
            ("UP", "Up"),
            ("DOWN", "Down"),
            ("A", "Button 1"),
            ("B", "Button 2"),
            ("START", "Start"),
        ),
    },
)


def list_systems() -> list[SystemInfo]:
    """Return a deep copy of the supported-system catalogue."""
    return [deepcopy(system) for system in _SYSTEMS]


def get_system_info(system_id: str) -> SystemInfo | None:
    """Return a deep copy of the metadata for a supported system, if any."""
    system = next((item for item in _SYSTEMS if item["id"] == system_id), None)
    return deepcopy(system) if system else None
