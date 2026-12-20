"""Tests for the public emulator catalogue."""

from portalbyte_mcp.catalog import SYSTEMS, get_system, list_supported_systems


def test_system_identifiers_are_unique() -> None:
    identifiers = [system.id for system in SYSTEMS]

    assert len(identifiers) == len(set(identifiers))


def test_every_system_has_a_name_and_normalized_extensions() -> None:
    for system in SYSTEMS:
        assert system.name
        assert system.extensions
        assert all(extension.startswith(".") for extension in system.extensions)


def test_list_supported_systems_returns_json_serializable_metadata() -> None:
    systems = list_supported_systems()

    assert len(systems) == len(SYSTEMS)
    assert {system["id"] for system in systems} == {
        "chip8",
        "atari2600",
        "gameboy",
        "nes",
        "mastersystem",
        "gamegear",
        "megadrive",
    }
    assert all(isinstance(system["extensions"], list) for system in systems)


def test_get_system_returns_expected_metadata() -> None:
    assert get_system("gameboy") == {
        "id": "gameboy",
        "name": "Game Boy / Game Boy Color",
        "extensions": [".gb", ".gbc"],
    }


def test_get_system_returns_none_for_unknown_identifier() -> None:
    assert get_system("not-a-console") is None
