"""Catalogue tests, including drift detection against the web system definitions."""

from __future__ import annotations

import re
from pathlib import Path

from portalbyte_mcp.catalog import get_system_info, list_systems

SYSTEMS_TS = Path(__file__).resolve().parents[2] / "web" / "src" / "emulator" / "systems.ts"
HEX_ACTIONS = list("0123456789ABCDEF")


def parse_web_systems() -> dict[str, dict[str, object]]:
    """Extract the facts the MCP catalogue mirrors from web/src/emulator/systems.ts."""
    source = SYSTEMS_TS.read_text(encoding="utf-8")
    body = source.split("export const SYSTEMS", 1)[1].split("export const SYSTEM_LIST", 1)[0]
    blocks = re.split(r"\n  (?=\w+: \{\n    id: ')", body)[1:]
    systems: dict[str, dict[str, object]] = {}
    for block in blocks:
        system_id = re.search(r"id: '(\w+)'", block).group(1)  # type: ignore[union-attr]
        extensions = re.search(r"extensions: \[([^\]]*)\]", block).group(1)  # type: ignore[union-attr]
        frame_rate = float(re.search(r"frameRate: ([\d.]+)", block).group(1))  # type: ignore[union-attr]
        if "HEX.map" in block:
            labels = {key: key for key in HEX_ACTIONS}
        else:
            labels = dict(re.findall(r"\{ id: '(\w+)', label: '([^']*)'", block))
        systems[system_id] = {
            "extensions": re.findall(r"'(\.\w+)'", extensions),
            "frame_rate_hz": frame_rate,
            "action_labels": labels,
        }
    return systems


def test_catalogue_matches_web_system_definitions() -> None:
    web = parse_web_systems()
    catalogue = {system["id"]: system for system in list_systems()}

    assert set(catalogue) == set(web), "Add or remove systems in both catalogues."
    for system_id, expected in web.items():
        system = catalogue[system_id]
        assert system["frame_rate_hz"] == expected["frame_rate_hz"], system_id
        assert system["extensions"] == expected["extensions"], system_id
        assert system["action_labels"] == expected["action_labels"], system_id
        assert set(system["actions"]) == set(expected["action_labels"]), system_id


def test_every_system_declares_consistent_actions() -> None:
    for system in list_systems():
        assert len(system["actions"]) == len(set(system["actions"]))
        assert set(system["actions"]) == set(system["action_labels"])
        assert system["description"].strip()


def test_lookup_returns_isolated_copies() -> None:
    system = get_system_info("gameboy")
    assert system is not None
    system["actions"].append("TURBO")
    system["action_labels"]["TURBO"] = "Turbo"

    fresh = get_system_info("gameboy")
    assert fresh is not None
    assert "TURBO" not in fresh["actions"]
    assert "TURBO" not in fresh["action_labels"]


def test_unknown_system_is_none() -> None:
    assert get_system_info("virtualboy") is None
