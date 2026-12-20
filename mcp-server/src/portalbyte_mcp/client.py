"""Async client for PortalByte's authenticated browser-session control plane.

The Better Auth session cookie is supplied by the MCP host through its environment.
It is never sent to the browser or included in WebSocket subprotocols.
"""

from __future__ import annotations

import asyncio
import json
import os
from collections.abc import Mapping
from datetime import UTC, datetime
from typing import Any
from urllib.parse import urlsplit
from uuid import UUID, uuid4

import httpx
from websockets.asyncio.client import ClientConnection, connect
from websockets.exceptions import ConnectionClosed

from portalbyte_mcp.protocol import (
    AdvanceFramesCommand,
    CommandEnvelope,
    InputCommand,
    RequestScreenshotCommand,
    SetPausedCommand,
)

MAX_SCREENSHOT_BYTES = 4 * 1024 * 1024
CONTROLLER_PROTOCOL = "portalbyte.controller.v1"


class PortalByteClientError(RuntimeError):
    """Raised when the PortalByte API or controller connection fails."""


class PortalByteControllerClient:
    """Owns one authenticated controller connection and its short-lived lease."""

    def __init__(
        self,
        *,
        api_url: str,
        session_cookie: str,
        controller_id: str = "portalbyte-mcp",
        lease_renew_interval: float = 10.0,
        http_client: httpx.AsyncClient | None = None,
    ) -> None:
        if not session_cookie.strip():
            raise ValueError("A Better Auth session cookie is required.")
        if not controller_id or len(controller_id) > 128:
            raise ValueError("controller_id must contain 1 to 128 characters.")
        parsed_url = urlsplit(api_url)
        if parsed_url.scheme not in {"http", "https"} or not parsed_url.netloc:
            raise ValueError("api_url must be an absolute HTTP(S) URL.")
        self.api_origin = f"{parsed_url.scheme}://{parsed_url.netloc}"
        api_path = parsed_url.path.rstrip("/")
        self.api_prefix = (
            api_path if api_path.endswith("/api/emulator") else f"{api_path}/api/emulator"
        )
        self.api_url = self.api_origin + self.api_prefix
        self.session_cookie = session_cookie
        self.controller_id = controller_id
        self.lease_renew_interval = lease_renew_interval
        self._http = http_client or httpx.AsyncClient(
            base_url=self.api_url + "/",
            headers={
                "Cookie": session_cookie,
                "Origin": self.api_origin,
            },
            timeout=httpx.Timeout(15.0),
        )
        self._owns_http = http_client is None
        self._socket: ClientConnection | None = None
        self._session_id: UUID | None = None
        self._lease_id: UUID | None = None
        self._sequence = 0
        self._receiver_task: asyncio.Task[None] | None = None
        self._renew_task: asyncio.Task[None] | None = None
        self._events: asyncio.Queue[dict[str, Any] | bytes] = asyncio.Queue()
        self._closed = False

    @classmethod
    def from_env(cls) -> PortalByteControllerClient:
        """Create a client from server-side environment configuration."""
        api_url = os.environ.get("PORTALBYTE_API_URL", "").strip()
        cookie = os.environ.get("PORTALBYTE_SESSION_COOKIE", "").strip()
        if not api_url:
            raise PortalByteClientError("PORTALBYTE_API_URL is not configured.")
        if not cookie:
            raise PortalByteClientError("PORTALBYTE_SESSION_COOKIE is not configured.")
        return cls(api_url=api_url, session_cookie=cookie)

    @property
    def connected(self) -> bool:
        return self._socket is not None and self._lease_id is not None and not self._closed

    @property
    def session_id(self) -> UUID | None:
        return self._session_id

    async def connect(self, session_id: UUID | str) -> None:
        """Connect to a user-owned browser session and acquire its agent lease."""
        if self._socket is not None:
            raise PortalByteClientError("This client is already connected.")
        self._closed = False
        self._session_id = UUID(str(session_id))
        path = f"/sessions/{self._session_id}"

        ticket_data = await self._request(
            "POST",
            f"{path}/controller-ticket",
            json={"controller_id": self.controller_id},
        )
        ticket = ticket_data.get("controller_ticket")
        ws_path = ticket_data.get("controller_websocket_path")
        if not isinstance(ticket, str) or not isinstance(ws_path, str):
            raise PortalByteClientError("PortalByte returned an invalid controller ticket.")

        ws_scheme = "wss" if urlsplit(self.api_origin).scheme == "https" else "ws"
        ws_url = f"{ws_scheme}://{urlsplit(self.api_origin).netloc}{ws_path}"
        try:
            self._socket = await connect(
                ws_url,
                subprotocols=[
                    CONTROLLER_PROTOCOL,
                    f"portalbyte.controller-ticket.{ticket}",
                ],
                max_size=MAX_SCREENSHOT_BYTES,
                open_timeout=15,
                ping_interval=20,
                ping_timeout=20,
            )
            if self._socket.subprotocol != CONTROLLER_PROTOCOL:
                raise PortalByteClientError(
                    "PortalByte negotiated an unexpected WebSocket protocol."
                )

            lease_data = await self._request(
                "POST",
                f"{path}/control-lease",
                json={"controller_id": self.controller_id},
            )
            lease = lease_data.get("lease")
            if not isinstance(lease, Mapping) or not isinstance(lease.get("lease_id"), str):
                raise PortalByteClientError("PortalByte did not grant an agent control lease.")
            self._lease_id = UUID(lease["lease_id"])
            self._receiver_task = asyncio.create_task(self._receive_loop())
            self._renew_task = asyncio.create_task(self._renew_loop())
        except Exception:
            await self.close()
            raise

    async def press(self, action_id: str, pressed: bool = True) -> str:
        """Press or release a declared emulator action."""
        command = InputCommand(kind="input", action_id=action_id, pressed=pressed)
        return await self._send_command(command)

    async def advance_frames(self, frames: int = 1) -> str:
        """Advance the emulator by 1 to 300 frames."""
        command = AdvanceFramesCommand(kind="advance_frames", frames=frames)
        return await self._send_command(command)

    async def set_paused(self, paused: bool) -> str:
        """Pause or resume the emulator."""
        command = SetPausedCommand(kind="set_paused", paused=paused)
        return await self._send_command(command)

    async def request_screenshot(self, timeout: float = 10.0) -> bytes:
        """Request a screenshot and return its binary image payload."""
        command_id = await self._send_command(RequestScreenshotCommand(kind="request_screenshot"))
        deadline = asyncio.get_running_loop().time() + timeout
        screenshot_event_received = False
        screenshot_data: bytes | None = None
        while True:
            remaining = deadline - asyncio.get_running_loop().time()
            if remaining <= 0:
                raise TimeoutError("Timed out waiting for the PortalByte screenshot.")
            item = await asyncio.wait_for(self._events.get(), timeout=remaining)
            if isinstance(item, bytes):
                if len(item) > MAX_SCREENSHOT_BYTES:
                    raise PortalByteClientError("Screenshot exceeds the 4 MiB limit.")
                # The browser bridge currently sends the binary frame before its
                # screenshot.ready JSON event. Buffer it until the matching event.
                screenshot_data = item
                if screenshot_event_received:
                    return screenshot_data
                continue
            event = item.get("event")
            if isinstance(event, dict):
                if (
                    event.get("kind") == "command.rejected"
                    and event.get("command_id") == command_id
                ):
                    raise PortalByteClientError(
                        f"Screenshot command rejected: {event.get('code', 'unknown')}"
                    )
                if (
                    event.get("kind") == "screenshot.ready"
                    and event.get("request_id") == command_id
                ):
                    screenshot_event_received = True
                    if screenshot_data is not None:
                        return screenshot_data
            if (
                item.get("command_id") == command_id
                and item.get("message_type") == "command.rejected"
            ):
                raise PortalByteClientError(
                    f"Screenshot command rejected: {item.get('code', 'unknown')}"
                )

    async def next_event(self, timeout: float | None = None) -> dict[str, Any] | bytes:
        """Read the next runtime event or binary screenshot frame."""
        if timeout is None:
            return await self._events.get()
        return await asyncio.wait_for(self._events.get(), timeout=timeout)

    async def _send_command(self, command: Any) -> str:
        if not self.connected or self._socket is None or self._session_id is None:
            raise PortalByteClientError("No active, leased PortalByte controller connection.")
        command_id = uuid4()
        envelope = CommandEnvelope(
            protocol_version="1.0",
            message_type="command",
            command_id=command_id,
            session_id=self._session_id,
            sequence=self._sequence + 1,
            sent_at=datetime.now(UTC),
            command=command,
        )
        self._sequence += 1
        await self._socket.send(
            json.dumps(envelope.model_dump(mode="json"), separators=(",", ":"))
        )
        return str(command_id)

    async def _request(self, method: str, path: str, **kwargs: Any) -> dict[str, Any]:
        response = await self._http.request(method, path.lstrip("/"), **kwargs)
        if response.status_code >= 400:
            detail = "request rejected"
            try:
                payload = response.json()
                if isinstance(payload, dict) and isinstance(payload.get("error"), str):
                    detail = payload["error"]
            except ValueError:
                pass
            raise PortalByteClientError(
                f"PortalByte API {method} {path} failed ({response.status_code}): {detail}"
            )
        payload = response.json()
        if not isinstance(payload, dict):
            raise PortalByteClientError("PortalByte returned an invalid API response.")
        return payload

    async def _receive_loop(self) -> None:
        assert self._socket is not None
        try:
            async for message in self._socket:
                if isinstance(message, bytes):
                    if len(message) > MAX_SCREENSHOT_BYTES:
                        raise PortalByteClientError("Screenshot exceeds the 4 MiB limit.")
                    await self._events.put(message)
                    continue
                try:
                    payload = json.loads(message)
                except json.JSONDecodeError as error:
                    raise PortalByteClientError("PortalByte sent invalid JSON.") from error
                if (
                    not isinstance(payload, dict)
                    or payload.get("session_id") != str(self._session_id)
                ):
                    raise PortalByteClientError("PortalByte sent a message for another session.")
                if payload.get("message_type") == "control.revoked":
                    self._lease_id = None
                    raise PortalByteClientError("The user revoked the agent control lease.")
                if payload.get("message_type") == "runtime.disconnected":
                    raise PortalByteClientError("The browser runtime disconnected.")
                await self._events.put(payload)
        except ConnectionClosed:
            if not self._closed:
                await self._events.put({
                    "message_type": "connection.closed",
                    "session_id": str(self._session_id),
                })
        except asyncio.CancelledError:
            raise
        except Exception as error:
            if not self._closed:
                await self._events.put({
                    "message_type": "client.error",
                    "session_id": str(self._session_id),
                    "message": str(error),
                })

    async def _renew_loop(self) -> None:
        while not self._closed and self._lease_id is not None and self._session_id is not None:
            await asyncio.sleep(self.lease_renew_interval)
            try:
                await self._request(
                    "PUT",
                    f"/sessions/{self._session_id}/control-lease",
                    json={
                        "controller_id": self.controller_id,
                        "lease_id": str(self._lease_id),
                    },
                )
            except Exception as error:
                self._lease_id = None
                await self._events.put({
                    "message_type": "control.renewal_failed",
                    "session_id": str(self._session_id),
                    "message": str(error),
                })
                return

    async def close(self) -> None:
        """Release the lease and close the controller connection."""
        if self._closed:
            return
        self._closed = True
        renew_task, receiver_task = self._renew_task, self._receiver_task
        self._renew_task = None
        self._receiver_task = None
        for task in (renew_task, receiver_task):
            if task is not None and task is not asyncio.current_task():
                task.cancel()
        if self._session_id is not None and self._lease_id is not None:
            try:
                await self._request("DELETE", f"/sessions/{self._session_id}/control-lease")
            except Exception:
                # The lease expires server-side even if explicit release fails.
                pass
        self._lease_id = None
        if self._socket is not None:
            await self._socket.close()
            self._socket = None
        for task in (renew_task, receiver_task):
            if task is not None and task is not asyncio.current_task():
                await asyncio.gather(task, return_exceptions=True)
        if self._owns_http:
            await self._http.aclose()

    async def __aenter__(self) -> PortalByteControllerClient:
        return self

    async def __aexit__(self, *_: object) -> None:
        await self.close()
