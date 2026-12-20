"""Read-only catalogue of emulator systems exposed by PortalByte MCP.

Keep this catalogue aligned with web/src/emulator/systems.ts. It contains public
system metadata only; it must never contain ROM data or user-specific information.
"""

from dataclasses import asdict, dataclass


@dataclass(frozen=True, slots=True)
class System:
    """Public metadata describing one supported emulated system."""

    id: str
    name: str
    extensions: tuple[str, ...]


SYSTEMS: tuple[System, ...] = (
    System("chip8", "CHIP-8", (".ch8",)),
    System("atari2600", "Atari 2600", (".a26", ".bin")),
    System("gameboy", "Game Boy / Game Boy Color", (".gb", ".gbc")),
    System("nes", "Nintendo Entertainment System", (".nes",)),
    System("mastersystem", "Sega Master System", (".sms",)),
    System("gamegear", "Sega Game Gear", (".gg",)),
    System("megadrive", "Sega Mega Drive / Genesis", (".md", ".gen", ".bin", ".smd")),
)


def list_supported_systems() -> list[dict[str, object]]:
    """Return JSON-serializable metadata for every supported system."""

    return [
        {
            "id": system.id,
            "name": system.name,
            "extensions": list(system.extensions),
        }
        for system in SYSTEMS
    ]


def get_system(system_id: str) -> dict[str, object] | None:
    """Return metadata for a system identifier, or None when it is unknown."""

    for system in SYSTEMS:
        if system.id == system_id:
            return {
                "id": system.id,
                "name": system.name,
                "extensions": list(system.extensions),
            }
    return None
