"""Protocol model and JSON Schema conformance tests."""

import json
from pathlib import Path
from uuid import uuid4

import pytest
from jsonschema import Draft202012Validator, FormatChecker
from pydantic import ValidationError

from portalbyte_mcp.protocol import (
    AdvanceFramesCommand,
    CommandEnvelope,
    ControlLease,
    EventEnvelope,
    InputCommand,
    SessionDescriptor,
)

SCHEMA_PATH = Path(__file__).resolve().parents[2] / "protocol" / "schema.json"
SCHEMA = json.loads(SCHEMA_PATH.read_text(encoding="utf-8"))
VALIDATOR = Draft202012Validator(SCHEMA, format_checker=FormatChecker())


def test_command_model_serialization_conforms_to_wire_schema() -> None:
    command = CommandEnvelope(
        protocol_version="1.0",
        message_type="command",
        command_id=uuid4(),
        session_id=uuid4(),
        sequence=0,
        sent_at="2026-12-20T10:00:00Z",
        command=InputCommand(kind="input", action_id="A", pressed=True),
    )

    VALIDATOR.validate(command.model_dump(mode="json"))


def test_event_model_serialization_conforms_to_wire_schema() -> None:
    event = EventEnvelope.model_validate(
        {
            "protocol_version": "1.0",
            "message_type": "event",
            "event_id": str(uuid4()),
            "session_id": str(uuid4()),
            "sequence": 1,
            "occurred_at": "2026-12-20T10:00:01Z",
            "event": {"kind": "frames.advanced", "frames": 60, "frame_number": 60},
        }
    )

    VALIDATOR.validate(event.model_dump(mode="json"))


def test_session_descriptor_and_control_lease_conform_to_schema() -> None:
    session_id = uuid4()
    session = SessionDescriptor(
        protocol_version="1.0",
        session_id=session_id,
        runtime="browser",
        status="running",
        system_id="gameboy",
        frame_rate=59.7275,
        created_at="2026-12-20T10:00:00Z",
        updated_at="2026-12-20T10:00:01Z",
    )
    lease = ControlLease(
        lease_id=uuid4(),
        session_id=session_id,
        controller_type="agent",
        controller_id="test-agent",
        expires_at="2026-12-20T10:01:00Z",
    )

    session_schema = {"$defs": SCHEMA["$defs"], "$ref": "#/$defs/SessionDescriptor"}
    lease_schema = {"$defs": SCHEMA["$defs"], "$ref": "#/$defs/ControlLease"}
    Draft202012Validator(session_schema, format_checker=FormatChecker()).validate(
        session.model_dump(mode="json")
    )
    Draft202012Validator(lease_schema, format_checker=FormatChecker()).validate(
        lease.model_dump(mode="json")
    )


@pytest.mark.parametrize("frames", [0, -1, 301])
def test_advance_frames_rejects_unbounded_batches(frames: int) -> None:
    with pytest.raises(ValidationError):
        AdvanceFramesCommand(kind="advance_frames", frames=frames)


def test_input_command_rejects_invalid_action_identifiers() -> None:
    with pytest.raises(ValidationError):
        InputCommand(kind="input", action_id="A B", pressed=True)


def test_protocol_models_reject_unknown_fields() -> None:
    with pytest.raises(ValidationError):
        InputCommand(kind="input", action_id="A", pressed=True, arbitrary="value")
