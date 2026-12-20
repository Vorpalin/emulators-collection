"""In-process fake PortalByte control plane (HTTP API + controller WebSocket)."""

from __future__ import annotations

import asyncio
import json
from collections.abc import Awaitable, Callable
from typing import Any
from uuid import uuid4

import httpx
from websockets.asyncio.server import Server, ServerConnection, serve

from portalbyte_mcp.client import CONTROLLER_PROTOCOL, PortalByteControllerClient

SESSION_ID = "11111111-1111-4111-8111-111111111111"
LEASE_ID = "22222222-2222-4222-8222-222222222222"

CommandHandler = Callable[["FakeControlPlane", dict[str, Any]], Awaitable[None]]


class FakeControlPlane:
    """Records API calls and received commands, and lets tests push messages."""

    def __init__(self) -> None:
        self.http_calls: list[tuple[str, str]] = []
        self.commands: list[dict[str, Any]] = []
        self.fail_renewal = False
        self.on_command: CommandHandler | None = None
        self._server: Server | None = None
        self._socket: ServerConnection | None = None
        self._socket_ready = asyncio.Event()
        self.port = 0

    async def start(self) -> None:
        self._server = await serve(
            self._handle_socket, "127.0.0.1", 0, subprotocols=[CONTROLLER_PROTOCOL]
        )
        self.port = self._server.sockets[0].getsockname()[1]

    async def stop(self) -> None:
        assert self._server is not None
        self._server.close()
        await self._server.wait_closed()

    def make_client(self, **kwargs: Any) -> PortalByteControllerClient:
        base = f"http://127.0.0.1:{self.port}"
        http = httpx.AsyncClient(
            base_url=f"{base}/api/emulator/",
            transport=httpx.MockTransport(self._handle_http),
        )
        return PortalByteControllerClient(
            api_url=base, session_cookie="session=secret", http_client=http, **kwargs
        )

    def _handle_http(self, request: httpx.Request) -> httpx.Response:
        self.http_calls.append((request.method, request.url.path))
        path = request.url.path
        if request.method == "POST" and path.endswith("/controller-ticket"):
            return httpx.Response(
                200, json={"controller_ticket": "ticket", "controller_websocket_path": "/ws"}
            )
        if request.method == "POST" and path.endswith("/control-lease"):
            return httpx.Response(200, json={"lease": {"lease_id": LEASE_ID}})
        if request.method == "PUT" and path.endswith("/control-lease"):
            if self.fail_renewal:
                return httpx.Response(409, json={"error": "lease revoked"})
            return httpx.Response(200, json={})
        if request.method == "DELETE" and path.endswith("/control-lease"):
            return httpx.Response(200, json={})
        return httpx.Response(404, json={"error": "not found"})

    async def _handle_socket(self, socket: ServerConnection) -> None:
        self._socket = socket
        self._socket_ready.set()
        async for message in socket:
            envelope = json.loads(message)
            self.commands.append(envelope)
            if self.on_command is not None:
                await self.on_command(self, envelope)

    async def socket(self) -> ServerConnection:
        await asyncio.wait_for(self._socket_ready.wait(), timeout=5)
        assert self._socket is not None
        return self._socket

    async def send_json(self, payload: dict[str, Any]) -> None:
        await (await self.socket()).send(json.dumps({"session_id": SESSION_ID, **payload}))

    async def send_event(self, event: dict[str, Any]) -> None:
        await self.send_json(
            {"message_type": "event", "event_id": str(uuid4()), "event": event}
        )

    async def send_binary(self, data: bytes) -> None:
        await (await self.socket()).send(data)

    async def close_socket(self) -> None:
        await (await self.socket()).close()


async def wait_until(predicate: Callable[[], bool], timeout: float = 3.0) -> None:
    deadline = asyncio.get_running_loop().time() + timeout
    while not predicate():
        if asyncio.get_running_loop().time() > deadline:
            raise AssertionError("Condition was not met in time.")
        await asyncio.sleep(0.005)
