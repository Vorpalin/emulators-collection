"""PortalByte MCP tools for metadata and browser-session gameplay."""
from __future__ import annotations

from typing import Any
from uuid import UUID

from mcp.server import MCPServer
from mcp.server.mcpserver import Image

from portalbyte_mcp.catalog import get_system_info as catalog_system_info
from portalbyte_mcp.catalog import list_systems as catalog_systems
from portalbyte_mcp.client import PortalByteClientError, PortalByteControllerClient

mcp = MCPServer("PortalByte")
_controller: PortalByteControllerClient | None = None

@mcp.tool()
def list_systems() -> list[dict[str, Any]]:
    """List emulator systems supported by PortalByte and their input actions."""
    return catalog_systems()

@mcp.tool()
def get_system_info(system_id: str) -> dict[str, Any]:
    """Get metadata and declared controls for one emulator system."""
    system = catalog_system_info(system_id)
    if system is None:
        raise ValueError(f"Unsupported emulator system: {system_id}")
    return system

@mcp.tool()
async def connect_to_session(session_id: str) -> dict[str, str]:
    """Connect to a browser session exposed by its owner and request agent control."""
    global _controller
    if _controller is not None:
        await _controller.close()
    controller = PortalByteControllerClient.from_env()
    await controller.connect(UUID(session_id))
    _controller = controller
    return {"status": "connected", "session_id": str(controller.session_id)}

def _require_controller() -> PortalByteControllerClient:
    if _controller is None or not _controller.connected:
        raise PortalByteClientError("No active PortalByte session. Call connect_to_session first.")
    return _controller

@mcp.tool()
async def press_button(action_id: str, pressed: bool = True) -> dict[str, str]:
    """Press or release a system action, such as UP, LEFT, A or START."""
    command_id = await _require_controller().press(action_id, pressed)
    return {
        "status": "sent",
        "command_id": command_id,
        "action_id": action_id,
        "pressed": str(pressed),
    }

@mcp.tool()
async def advance_frames(frames: int = 1) -> dict[str, str]:
    """Advance the emulator by 1–300 frames."""
    command_id = await _require_controller().advance_frames(frames)
    return {"status": "sent", "command_id": command_id, "frames": str(frames)}

@mcp.tool()
async def set_paused(paused: bool) -> dict[str, str]:
    """Pause or resume the active emulator session."""
    command_id = await _require_controller().set_paused(paused)
    return {"status": "sent", "command_id": command_id, "paused": str(paused)}

@mcp.tool()
async def read_runtime_event(timeout: float = 5.0) -> dict[str, Any]:
    """Wait for the next runtime event, such as command acceptance or frame advancement."""
    controller = _require_controller()
    while True:
        item = await controller.next_event(timeout=timeout)
        if isinstance(item, dict):
            return item


@mcp.tool()
async def get_screenshot(timeout: float = 10.0) -> Image:
    """Capture the current game screen and return it as an MCP image."""
    data = await _require_controller().request_screenshot(timeout=timeout)
    return Image(data=data, format="png")

@mcp.tool()
async def disconnect_from_session() -> dict[str, str]:
    """Release the agent control lease and disconnect from the browser session."""
    global _controller
    if _controller is None:
        return {"status": "disconnected"}
    await _controller.close()
    _controller = None
    return {"status": "disconnected"}

def run() -> None:
    """Run the MCP server over stdio."""
    mcp.run(transport="stdio")
