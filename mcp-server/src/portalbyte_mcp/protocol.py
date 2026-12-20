"""Typed Python models for the versioned PortalByte runtime protocol.

The normative, language-neutral wire contract lives in protocol/schema.json.
These Pydantic models provide validation and serialization for Python adapters.
"""

from datetime import datetime
from typing import Annotated, Literal
from uuid import UUID

from pydantic import BaseModel, ConfigDict, Field


class ProtocolModel(BaseModel):
    """Base model that rejects unknown wire fields."""

    model_config = ConfigDict(extra="forbid", frozen=True)


RuntimeKind = Literal["browser", "remote"]
SessionStatus = Literal[
    "created",
    "waiting_for_runtime",
    "ready",
    "running",
    "paused",
    "stopping",
    "stopped",
    "failed",
    "expired",
]


class InputCommand(ProtocolModel):
    kind: Literal["input"]
    action_id: Annotated[str, Field(min_length=1, max_length=32, pattern=r"^[A-Za-z0-9_-]+$")]
    pressed: bool


class AdvanceFramesCommand(ProtocolModel):
    kind: Literal["advance_frames"]
    frames: Annotated[int, Field(ge=1, le=300)]


class SetPausedCommand(ProtocolModel):
    kind: Literal["set_paused"]
    paused: bool


class RequestScreenshotCommand(ProtocolModel):
    kind: Literal["request_screenshot"]


EmulatorCommand = Annotated[
    InputCommand | AdvanceFramesCommand | SetPausedCommand | RequestScreenshotCommand,
    Field(discriminator="kind"),
]


class CommandEnvelope(ProtocolModel):
    protocol_version: Literal["1.0"]
    message_type: Literal["command"]
    command_id: UUID
    session_id: UUID
    sequence: Annotated[int, Field(ge=0)]
    sent_at: datetime
    command: EmulatorCommand


class RuntimeReadyEvent(ProtocolModel):
    kind: Literal["runtime.ready"]
    runtime: RuntimeKind


class SessionStatusEvent(ProtocolModel):
    kind: Literal["session.status"]
    status: SessionStatus


class CommandAcceptedEvent(ProtocolModel):
    kind: Literal["command.accepted"]
    command_id: UUID


class CommandRejectedEvent(ProtocolModel):
    kind: Literal["command.rejected"]
    command_id: UUID
    code: Annotated[str, Field(min_length=1, max_length=64)]
    message: Annotated[str, Field(min_length=1, max_length=512)]


class InputAppliedEvent(ProtocolModel):
    kind: Literal["input.applied"]
    action_id: Annotated[str, Field(min_length=1, max_length=32, pattern=r"^[A-Za-z0-9_-]+$")]
    pressed: bool


class FramesAdvancedEvent(ProtocolModel):
    kind: Literal["frames.advanced"]
    frames: Annotated[int, Field(ge=1, le=300)]
    frame_number: Annotated[int, Field(ge=0)]


class ScreenshotReadyEvent(ProtocolModel):
    kind: Literal["screenshot.ready"]
    request_id: UUID
    frame_number: Annotated[int, Field(ge=0)]
    content_type: Literal["image/png", "image/jpeg", "image/webp"]


class RuntimeErrorEvent(ProtocolModel):
    kind: Literal["runtime.error"]
    code: Annotated[str, Field(min_length=1, max_length=64)]
    message: Annotated[str, Field(min_length=1, max_length=512)]
    retryable: bool


class SessionClosedEvent(ProtocolModel):
    kind: Literal["session.closed"]
    reason: Annotated[str, Field(min_length=1, max_length=128)]


EmulatorEvent = Annotated[
    RuntimeReadyEvent
    | SessionStatusEvent
    | CommandAcceptedEvent
    | CommandRejectedEvent
    | InputAppliedEvent
    | FramesAdvancedEvent
    | ScreenshotReadyEvent
    | RuntimeErrorEvent
    | SessionClosedEvent,
    Field(discriminator="kind"),
]


class EventEnvelope(ProtocolModel):
    protocol_version: Literal["1.0"]
    message_type: Literal["event"]
    event_id: UUID
    session_id: UUID
    sequence: Annotated[int, Field(ge=0)]
    occurred_at: datetime
    event: EmulatorEvent


class SessionDescriptor(ProtocolModel):
    protocol_version: Literal["1.0"]
    session_id: UUID
    runtime: RuntimeKind
    status: SessionStatus
    system_id: Annotated[str, Field(min_length=1, max_length=32)]
    frame_rate: Annotated[float, Field(gt=0, le=240)]
    created_at: datetime
    updated_at: datetime


class ControlLease(ProtocolModel):
    lease_id: UUID
    session_id: UUID
    controller_type: Literal["user", "agent"]
    controller_id: Annotated[str, Field(min_length=1, max_length=128)]
    expires_at: datetime
