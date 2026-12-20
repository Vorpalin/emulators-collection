"""PortalByte MCP tools for metadata and browser-session gameplay."""

from __future__ import annotations

import functools
import json
from collections.abc import Awaitable, Callable
from typing import Any, Literal, ParamSpec, TypeVar
from uuid import UUID

import httpx
from mcp.server import MCPServer
from mcp.server.mcpserver import Image
from mcp.server.mcpserver.exceptions import ResourceNotFoundError, ToolError
from pydantic import BaseModel

from portalbyte_mcp.catalog import get_system_info as catalog_system_info
from portalbyte_mcp.catalog import list_systems as catalog_systems
from portalbyte_mcp.client import PortalByteClientError, PortalByteControllerClient

mcp = MCPServer(
    "PortalByte",
    instructions=(
        "PortalByte exposes retro emulator metadata and, once the user has chosen "
        "'Expose to MCP' in the player, explicitly authorised control of that browser "
        "session. Call connect_to_session first; the user can revoke control at any time."
    ),
)
_controller: PortalByteControllerClient | None = None

P = ParamSpec("P")
R = TypeVar("R")


def _expected_errors(fn: Callable[P, Awaitable[R]]) -> Callable[P, Awaitable[R]]:
    """Report anticipated failures to the agent instead of a generic crash message.

    The SDK hides the text of any exception other than ``ToolError`` from the model,
    which would turn "call connect_to_session first" into "Error executing tool".
    """

    @functools.wraps(fn)
    async def wrapper(*args: P.args, **kwargs: P.kwargs) -> R:
        try:
            return await fn(*args, **kwargs)
        except (PortalByteClientError, ValueError, TimeoutError, httpx.HTTPError) as error:
            raise ToolError(str(error)) from error

    return wrapper


class SessionConnection(BaseModel):
    status: Literal["connected", "disconnected"]
    session_id: str | None = None


class CommandSent(BaseModel):
    status: Literal["sent"] = "sent"
    command_id: str
    action_id: str | None = None
    pressed: bool | None = None
    frames: int | None = None
    paused: bool | None = None


class RuntimeEvent(BaseModel):
    """Next runtime message, or ``status="timeout"`` when nothing arrived in time."""

    status: Literal["event", "timeout"]
    event: dict[str, Any] | None = None


# --- Catalogue -----------------------------------------------------------------------


@mcp.tool()
def list_systems() -> list[dict[str, Any]]:
    """List emulator systems supported by PortalByte and their input actions."""
    return [dict(system) for system in catalog_systems()]


@mcp.tool()
def get_system_info(system_id: str) -> dict[str, Any]:
    """Get metadata and declared controls for one emulator system."""
    system = catalog_system_info(system_id)
    if system is None:
        known = ", ".join(item["id"] for item in catalog_systems())
        raise ToolError(f"Unsupported emulator system: {system_id}. Known systems: {known}.")
    return dict(system)


@mcp.resource("portalbyte://systems", mime_type="application/json")
def systems_resource() -> str:
    """The full catalogue of supported emulator systems."""
    return json.dumps(catalog_systems(), indent=2)


@mcp.resource("portalbyte://systems/{system_id}", mime_type="application/json")
def system_resource(system_id: str) -> str:
    """Metadata and declared controls for one emulator system."""
    system = catalog_system_info(system_id)
    if system is None:
        raise ResourceNotFoundError(f"Unsupported emulator system: {system_id}")
    return json.dumps(system, indent=2)


# --- Browser-session control ---------------------------------------------------------


def _require_controller() -> PortalByteControllerClient:
    if _controller is None or not _controller.connected:
        raise PortalByteClientError("No active PortalByte session. Call connect_to_session first.")
    return _controller


@mcp.tool()
@_expected_errors
async def connect_to_session(session_id: str) -> SessionConnection:
    """Connect to a browser session exposed by its owner and request agent control."""
    global _controller
    try:
        UUID(session_id)
    except ValueError as error:
        raise PortalByteClientError("session_id must be a valid UUID.") from error
    if _controller is not None:
        await _controller.close()
        _controller = None
    controller = PortalByteControllerClient.from_env()
    await controller.connect(session_id)
    _controller = controller
    return SessionConnection(status="connected", session_id=str(controller.session_id))


@mcp.tool()
@_expected_errors
async def press_button(action_id: str, pressed: bool = True) -> CommandSent:
    """Press or release a system action, such as UP, LEFT, A or START."""
    command_id = await _require_controller().press(action_id, pressed)
    return CommandSent(command_id=command_id, action_id=action_id, pressed=pressed)


@mcp.tool()
@_expected_errors
async def advance_frames(frames: int = 1) -> CommandSent:
    """Advance the emulator by 1–300 frames."""
    command_id = await _require_controller().advance_frames(frames)
    return CommandSent(command_id=command_id, frames=frames)


@mcp.tool()
@_expected_errors
async def set_paused(paused: bool) -> CommandSent:
    """Pause or resume the active emulator session."""
    command_id = await _require_controller().set_paused(paused)
    return CommandSent(command_id=command_id, paused=paused)


@mcp.tool()
@_expected_errors
async def read_runtime_event(timeout: float = 5.0) -> RuntimeEvent:
    """Wait up to ``timeout`` seconds (0–60) for the next runtime event.

    Events include command acceptance/rejection, frame advancement, and connection
    notices such as ``control.revoked`` or ``runtime.disconnected``.
    """
    controller = _require_controller_or_pending_events()
    bounded = min(max(timeout, 0.0), 60.0)
    try:
        event = await controller.next_event(timeout=bounded)
    except TimeoutError:
        return RuntimeEvent(status="timeout")
    return RuntimeEvent(status="event", event=event)


def _require_controller_or_pending_events() -> PortalByteControllerClient:
    """Allow draining the final notices (revocation, disconnect) after control ended."""
    if _controller is None:
        raise PortalByteClientError("No active PortalByte session. Call connect_to_session first.")
    return _controller


@mcp.tool()
@_expected_errors
async def get_screenshot(timeout: float = 10.0) -> Image:
    """Capture the current game screen and return it as an MCP image."""
    data = await _require_controller().request_screenshot(timeout=min(max(timeout, 0.1), 60.0))
    return Image(data=data, format="png")


@mcp.tool()
@_expected_errors
async def disconnect_from_session() -> SessionConnection:
    """Release the agent control lease and disconnect from the browser session."""
    global _controller
    controller, _controller = _controller, None
    if controller is not None:
        await controller.close()
    return SessionConnection(status="disconnected")


def run() -> None:
    """Run the MCP server over stdio."""
    mcp.run(transport="stdio")
