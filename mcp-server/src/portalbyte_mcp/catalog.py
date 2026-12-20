"""Static metadata for emulator systems supported by PortalByte."""

from typing import TypedDict



class SystemInfo(TypedDict):
    id: str
    name: str
    description: str
    frame_rate: str
    actions: list[str]


_SYSTEMS: tuple[SystemInfo, ...] = (
    {
        "id": "chip8",
        "name": "CHIP-8",
        "description": "CHIP-8 virtual machine.",
        "frame_rate": "60 Hz",
        "actions": list("0123456789ABCDEF"),
    },
    {
        "id": "atari2600",
        "name": "Atari 2600",
        "description": "Atari 2600 console.",
        "frame_rate": "59.92 Hz",
        "actions": ["RIGHT", "LEFT", "DOWN", "UP", "FIRE", "RESET", "SELECT"],
    },
    {
        "id": "gameboy",
        "name": "Game Boy",
        "description": "Original Nintendo Game Boy.",
        "frame_rate": "59.7275 Hz",
        "actions": ["UP", "DOWN", "LEFT", "RIGHT", "A", "B", "START", "SELECT"],
    },
    {
        "id": "nes",
        "name": "Nintendo Entertainment System",
        "description": "Nintendo Entertainment System.",
        "frame_rate": "60.0988 Hz",
        "actions": ["UP", "DOWN", "LEFT", "RIGHT", "A", "B", "START", "SELECT"],
    },
    {
        "id": "mastersystem",
        "name": "Sega Master System",
        "description": "Sega Master System.",
        "frame_rate": "59.92 Hz",
        "actions": ["RIGHT", "LEFT", "UP", "DOWN", "A", "B", "START"],
    },
    {
        "id": "gamegear",
        "name": "Sega Game Gear",
        "description": "Sega Game Gear.",
        "frame_rate": "59.92 Hz",
        "actions": ["RIGHT", "LEFT", "UP", "DOWN", "A", "B", "START"],
    },
    {
        "id": "megadrive",
        "name": "Sega Mega Drive",
        "description": "Sega Mega Drive.",
        "frame_rate": "59.92 Hz",
        "actions": [
            "RIGHT", "LEFT", "UP", "DOWN", "A", "B",
            "C", "START", "X", "Y", "Z", "MODE",
        ],
    },
)


def list_systems() -> list[SystemInfo]:
    """Return a copy of the supported-system catalogue."""
    return [dict(system) for system in _SYSTEMS]


def get_system_info(system_id: str) -> SystemInfo | None:
    """Return metadata for a supported system."""
    system = next((item for item in _SYSTEMS if item["id"] == system_id), None)
    return dict(system) if system else None
