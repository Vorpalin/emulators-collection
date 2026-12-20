"""Async client for PortalByte's authenticated browser-session control plane.

The Better Auth session cookie is supplied by the MCP host through its environment.
It is never sent to the browser or included in WebSocket subprotocols.
"""

from __future__ import annotations

import asyncio
import json
import os
from collections.abc import Mapping
from dataclasses import dataclass, field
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
MAX_QUEUED_EVENTS = 256


class PortalByteClientError(RuntimeError):
    """Raised when the PortalByte API or controller connection fails."""


@dataclass
class _ScreenshotWaiter:
    """State of the single screenshot request that is currently in flight."""

    done: asyncio.Future[bytes]
    data: bytes | None = None
    ready: bool = False
    error: str | None = field(default=None)

    def try_complete(self) -> None:
        if self.ready and self.data is not None and not self.done.done():
            self.done.set_result(self.data)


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
        self._events: asyncio.Queue[dict[str, Any]] = asyncio.Queue(maxsize=MAX_QUEUED_EVENTS)
        self._send_lock = asyncio.Lock()
        self._screenshot_lock = asyncio.Lock()
        self._screenshot_waiter: _ScreenshotWaiter | None = None
        self._screenshot_command_id: str | None = None
        self._terminated_reason: str | None = None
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
        return (
            self._socket is not None
            and self._lease_id is not None
            and not self._closed
            and self._terminated_reason is None
        )

    @property
    def session_id(self) -> UUID | None:
        return self._session_id

    async def connect(self, session_id: UUID | str) -> None:
        """Connect to a user-owned browser session and acquire its agent lease."""
        if self._socket is not None:
            raise PortalByteClientError("This client is already connected.")
        try:
            parsed_session_id = UUID(str(session_id))
        except ValueError as error:
            raise PortalByteClientError("session_id must be a valid UUID.") from error
        self._closed = False
        self._terminated_reason = None
        self._session_id = parsed_session_id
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
        """Request a screenshot and return its binary image payload.

        Only one screenshot may be in flight. The browser bridge sends the binary
        frame *before* its ``screenshot.ready`` metadata event, and binary frames carry
        no identifier, so frames that arrive while no request is pending are discarded
        as stale instead of being matched to a later request.
        """
        async with self._screenshot_lock:
            loop = asyncio.get_running_loop()
            command_id = uuid4()
            waiter = _ScreenshotWaiter(done=loop.create_future())
            self._screenshot_waiter = waiter
            self._screenshot_command_id = str(command_id)
            try:
                await self._send_command(
                    RequestScreenshotCommand(kind="request_screenshot"), command_id=command_id
                )
                return await asyncio.wait_for(waiter.done, timeout=timeout)
            except TimeoutError as error:
                raise TimeoutError("Timed out waiting for the PortalByte screenshot.") from error
            finally:
                self._screenshot_waiter = None
                self._screenshot_command_id = None

    async def next_event(self, timeout: float | None = None) -> dict[str, Any]:
        """Read the next runtime event (binary screenshot frames are never queued here).

        Raises ``TimeoutError`` when no event arrives within ``timeout`` seconds.
        """
        if timeout is None:
            return await self._events.get()
        try:
            return await asyncio.wait_for(self._events.get(), timeout=timeout)
        except TimeoutError as error:
            raise TimeoutError("No PortalByte runtime event arrived in time.") from error

    def _publish(self, event: dict[str, Any]) -> None:
        """Queue an event for the agent, dropping the oldest one when the queue is full."""
        if self._events.full():
            self._events.get_nowait()
        self._events.put_nowait(event)

    def _terminate(self, reason: str, event: dict[str, Any] | None = None) -> None:
        """Mark the connection unusable and fail any screenshot still pending."""
        if self._terminated_reason is None:
            self._terminated_reason = reason
        self._lease_id = None
        waiter = self._screenshot_waiter
        if waiter is not None and not waiter.done.done():
            waiter.done.set_exception(PortalByteClientError(reason))
        if event is not None:
            self._publish(event)

    async def _send_command(self, command: Any, *, command_id: UUID | None = None) -> str:
        if not self.connected or self._socket is None or self._session_id is None:
            detail = f" ({self._terminated_reason})" if self._terminated_reason else ""
            raise PortalByteClientError(
                f"No active, leased PortalByte controller connection{detail}."
            )
        async with self._send_lock:
            sequence = self._sequence + 1
            command_id = command_id or uuid4()
            envelope = CommandEnvelope(
                protocol_version="1.0",
                message_type="command",
                command_id=command_id,
                session_id=self._session_id,
                sequence=sequence,
                sent_at=datetime.now(UTC),
                command=command,
            )
            await self._socket.send(
                json.dumps(envelope.model_dump(mode="json"), separators=(",", ":"))
            )
            # Only consume the sequence number once the frame was actually sent.
            self._sequence = sequence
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

    def _handle_binary(self, message: bytes) -> None:
        if len(message) > MAX_SCREENSHOT_BYTES:
            raise PortalByteClientError("Screenshot exceeds the 4 MiB limit.")
        waiter = self._screenshot_waiter
        if waiter is None or waiter.done.done():
            return  # Stale frame: no request is waiting for it.
        waiter.data = message
        waiter.try_complete()

    def _handle_payload(self, payload: dict[str, Any]) -> None:
        message_type = payload.get("message_type")
        if message_type == "control.revoked":
            self._terminate(
                "The user revoked the agent control lease.",
                {"message_type": "control.revoked", "session_id": payload["session_id"]},
            )
            return
        if message_type == "runtime.disconnected":
            self._terminate(
                "The browser runtime disconnected.",
                {"message_type": "runtime.disconnected", "session_id": payload["session_id"]},
            )
            return

        waiter = self._screenshot_waiter
        command_id = self._screenshot_command_id
        event = payload.get("event")
        if waiter is not None and command_id is not None and not waiter.done.done():
            if isinstance(event, dict):
                kind = event.get("kind")
                if kind == "screenshot.ready" and event.get("request_id") == command_id:
                    waiter.ready = True
                    waiter.try_complete()
                    return
                if kind == "command.rejected" and event.get("command_id") == command_id:
                    code = event.get("code", "unknown")
                    waiter.done.set_exception(
                        PortalByteClientError(f"Screenshot command rejected: {code}")
                    )
                    return
            if message_type == "command.rejected" and payload.get("command_id") == command_id:
                code = payload.get("code", "unknown")
                waiter.done.set_exception(
                    PortalByteClientError(f"Screenshot command rejected: {code}")
                )
                return
        self._publish(payload)

    async def _receive_loop(self) -> None:
        assert self._socket is not None
        try:
            async for message in self._socket:
                if isinstance(message, bytes):
                    self._handle_binary(message)
                    continue
                try:
                    payload = json.loads(message)
                except json.JSONDecodeError as error:
                    raise PortalByteClientError("PortalByte sent invalid JSON.") from error
                if not isinstance(payload, dict) or payload.get("session_id") != str(
                    self._session_id
                ):
                    raise PortalByteClientError("PortalByte sent a message for another session.")
                self._handle_payload(payload)
                if self._terminated_reason is not None:
                    return
        except ConnectionClosed:
            if not self._closed:
                self._terminate(
                    "The PortalByte connection was closed.",
                    {"message_type": "connection.closed", "session_id": str(self._session_id)},
                )
        except asyncio.CancelledError:
            raise
        except Exception as error:
            if not self._closed:
                self._terminate(
                    str(error),
                    {
                        "message_type": "client.error",
                        "session_id": str(self._session_id),
                        "message": str(error),
                    },
                )
        else:
            if not self._closed and self._terminated_reason is None:
                self._terminate(
                    "The PortalByte connection was closed.",
                    {"message_type": "connection.closed", "session_id": str(self._session_id)},
                )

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
                self._terminate(
                    "The agent control lease could not be renewed.",
                    {
                        "message_type": "control.renewal_failed",
                        "session_id": str(self._session_id),
                        "message": str(error),
                    },
                )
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
