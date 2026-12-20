import { env } from "cloudflare:workers";
import { beforeEach, describe, expect, it, vi } from "vitest";
import { createApp } from "../src/index";

const getSessionMock = vi.fn();
const app = createApp(() => ({
  api: { getSession: getSessionMock },
  handler: vi.fn(),
}) as never);

function fetchEmulator(
  path: string,
  options: {
    method?: string;
    userId?: string;
    origin?: string | null;
    body?: string;
  } = {},
) {
  const headers = new Headers();
  if (options.origin !== null) headers.set("Origin", options.origin ?? env.APP_ORIGIN);
  if (options.userId) headers.set("x-test-user-id", options.userId);
  if (options.body !== undefined) headers.set("Content-Type", "application/json");
  return app.fetch(
    new Request(new URL(path, env.APP_ORIGIN), {
      method: options.method ?? "GET",
      headers,
      body: options.body,
    }),
    env,
  );
}

async function createSession(userId = "user-a") {
  const response = await fetchEmulator("/api/emulator/sessions", {
    method: "POST",
    userId,
    body: JSON.stringify({ system_id: "chip8" }),
  });
  expect(response.status).toBe(201);
  return response.json<{
    session: { session_id: string; status: string; system_id: string; runtime_connected: boolean };
    runtime_ticket: string;
    runtime_websocket_path: string;
  }>();
}

async function connectRuntime(created: Awaited<ReturnType<typeof createSession>>) {
  const response = await app.fetch(
    new Request(
      new URL(created.runtime_websocket_path, env.APP_ORIGIN),
      {
        headers: {
          Upgrade: "websocket",
          Origin: env.APP_ORIGIN,
          "Sec-WebSocket-Protocol": `portalbyte.runtime.v1, portalbyte.ticket.${created.runtime_ticket}`,
        },
      },
    ),
    env,
  );
  expect(response.status).toBe(101);
}

describe("Emulator session API", () => {
  beforeEach(() => {
    vi.clearAllMocks();
    getSessionMock.mockImplementation(async ({ headers }: { headers: Headers }) => {
      const userId = headers.get("x-test-user-id");
      return userId ? { user: { id: userId } } : null;
    });
  });

  it("requires an authenticated account to create a session", async () => {
    const response = await fetchEmulator("/api/emulator/sessions", {
      method: "POST",
      body: JSON.stringify({ system_id: "chip8" }),
    });
    expect(response.status).toBe(401);
  });

  it("requires the configured origin for session creation", async () => {
    const response = await fetchEmulator("/api/emulator/sessions", {
      method: "POST",
      userId: "user-a",
      origin: "https://attacker.example",
      body: JSON.stringify({ system_id: "chip8" }),
    });
    expect(response.status).toBe(403);
  });

  it.each([
    ["unsupported system", { system_id: "unknown" }],
    ["extra properties", { system_id: "chip8", owner_id: "attacker" }],
    ["missing system", {}],
    ["non-object payload", null],
  ])("rejects invalid session payloads: %s", async (_label, payload) => {
    const response = await fetchEmulator("/api/emulator/sessions", {
      method: "POST",
      userId: "user-a",
      body: JSON.stringify(payload),
    });
    expect(response.status).toBe(400);
  });

  it("creates a browser session and returns a short-lived runtime ticket", async () => {
    const result = await createSession();
    expect(result.session).toMatchObject({
      status: "waiting_for_runtime",
      runtime: "browser",
      system_id: "chip8",
      runtime_connected: false,
    });
    expect(result.runtime_ticket).toMatch(/^[a-f0-9]{64}$/);
    expect(result.runtime_websocket_path).toBe(
      `/api/emulator/sessions/${result.session.session_id}/runtime`,
    );
  });

  it("allows only the owning account to read a session", async () => {
    const created = await createSession("user-a");
    const own = await fetchEmulator(
      `/api/emulator/sessions/${created.session.session_id}`,
      { userId: "user-a" },
    );
    const other = await fetchEmulator(
      `/api/emulator/sessions/${created.session.session_id}`,
      { userId: "user-b" },
    );
    expect(own.status).toBe(200);
    expect(other.status).toBe(404);
  });

  it("issues a fresh one-time runtime ticket only to the owner", async () => {
    const created = await createSession();
    const response = await fetchEmulator(
      `/api/emulator/sessions/${created.session.session_id}/runtime-ticket`,
      { method: "POST", userId: "user-a" },
    );
    const result = await response.json<{ runtime_ticket: string }>();
    expect(response.status).toBe(200);
    expect(result.runtime_ticket).toMatch(/^[a-f0-9]{64}$/);
    expect(result.runtime_ticket).not.toBe(created.runtime_ticket);

    const denied = await fetchEmulator(
      `/api/emulator/sessions/${created.session.session_id}/runtime-ticket`,
      { method: "POST", userId: "user-b" },
    );
    expect(denied.status).toBe(404);
  });


  it("authenticates the runtime WebSocket with a one-time ticket", async () => {
    const created = await createSession();
    const request = () => new Request(
      new URL(`/api/emulator/sessions/${created.session.session_id}/runtime`, env.APP_ORIGIN),
      {
        headers: {
          Upgrade: "websocket",
          Origin: env.APP_ORIGIN,
          "Sec-WebSocket-Protocol": `portalbyte.runtime.v1, portalbyte.ticket.${created.runtime_ticket}`,
        },
      },
    );

    // A one-time runtime ticket is sufficient; the socket handshake does not need
    // the browser's Better Auth cookie.
    const accepted = await app.fetch(request(), env);
    expect(accepted.status).toBe(101);

    const reused = await app.fetch(request(), env);
    expect(reused.status).toBe(401);

  });

  it("issues a controller ticket only to the session owner", async () => {
    const created = await createSession();
    await connectRuntime(created);

    const denied = await fetchEmulator(
      `/api/emulator/sessions/${created.session.session_id}/controller-ticket`,
      {
        method: "POST",
        userId: "user-b",
        body: JSON.stringify({ controller_id: "agent-test" }),
      },
    );
    expect(denied.status).toBe(404);

    const issued = await fetchEmulator(
      `/api/emulator/sessions/${created.session.session_id}/controller-ticket`,
      {
        method: "POST",
        userId: "user-a",
        body: JSON.stringify({ controller_id: "agent-test" }),
      },
    );
    expect(issued.status).toBe(200);
    expect(await issued.json()).toMatchObject({
      controller_websocket_path: `/api/emulator/sessions/${created.session.session_id}/controller`,
    });
  });

  it("grants and revokes an agent lease only after its controller connects", async () => {
    const created = await createSession();
    await connectRuntime(created);

    const ticketResponse = await fetchEmulator(
      `/api/emulator/sessions/${created.session.session_id}/controller-ticket`,
      {
        method: "POST",
        userId: "user-a",
        body: JSON.stringify({ controller_id: "agent-test" }),
      },
    );
    const ticket = await ticketResponse.json<{ controller_ticket: string }>();
    const controllerRequest = (origin?: string) =>
      new Request(
        new URL(
          `/api/emulator/sessions/${created.session.session_id}/controller`,
          env.APP_ORIGIN,
        ),
        {
          headers: {
            ...(origin ? { Origin: origin } : {}),
            Upgrade: "websocket",
            "Sec-WebSocket-Protocol": `portalbyte.controller.v1, portalbyte.controller-ticket.${ticket.controller_ticket}`,
          },
        },
      );
    const foreignOrigin = await app.fetch(
      controllerRequest("https://attacker.example"),
      env,
    );
    expect(foreignOrigin.status).toBe(403);

    const controller = await app.fetch(controllerRequest(), env);
    expect(controller.status).toBe(101);

    const granted = await fetchEmulator(
      `/api/emulator/sessions/${created.session.session_id}/control-lease`,
      {
        method: "POST",
        userId: "user-a",
        body: JSON.stringify({ controller_id: "agent-test" }),
      },
    );
    expect(granted.status).toBe(200);
    const grantedResult = await granted.json<{ lease: { lease_id: string } }>();
    expect(grantedResult).toMatchObject({
      lease: {
        session_id: created.session.session_id,
        controller_type: "agent",
        controller_id: "agent-test",
      },
    });

    const lease = grantedResult.lease;
    const renewed = await fetchEmulator(
      `/api/emulator/sessions/${created.session.session_id}/control-lease`,
      {
        method: "PUT",
        userId: "user-a",
        body: JSON.stringify({ controller_id: "agent-test", lease_id: lease.lease_id }),
      },
    );
    expect(renewed.status).toBe(200);
    expect(await renewed.json()).toMatchObject({ lease: { lease_id: lease.lease_id } });

    const revoked = await fetchEmulator(
      `/api/emulator/sessions/${created.session.session_id}/control-lease`,
      { method: "DELETE", userId: "user-a" },
    );
    expect(revoked.status).toBe(200);
    expect(await revoked.json()).toEqual({ status: "revoked" });
  });

  it("exposes owner-checked stateless MCP RPCs without a controller WebSocket", async () => {
    const created = await createSession("user-a");
    const stub = env.EMULATOR_SESSIONS.getByName(created.session.session_id);

    expect(await stub.getMcpSnapshot("user-b")).toBeNull();
    expect(await stub.getMcpSnapshot("user-a")).toMatchObject({
      runtime_connected: false,
      active_lease: false,
    });

    await connectRuntime(created);
    const granted = await stub.grantMcpLease("user-a", "mcp-client:test-client");
    expect(granted).toMatchObject({
      session_id: created.session.session_id,
      controller_type: "agent",
      controller_id: "mcp-client:test-client",
    });
    expect(granted?.lease_id).toMatch(
      /^[0-9a-f]{8}-[0-9a-f]{4}-[1-8][0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}$/i,
    );

    const snapshot = await stub.getMcpSnapshot("user-a");
    expect(snapshot?.active_lease).toBe(true);
    expect(await stub.renewMcpLease("user-b", "mcp-client:test-client", granted!.lease_id)).toBeNull();

    const command = await stub.sendMcpCommand(
      "user-a",
      "mcp-client:test-client",
      granted!.lease_id,
      { kind: "advance_frames", frames: 10 },
    );
    expect(command?.sequence).toBe(1);
    expect(command?.command_id).toMatch(
      /^[0-9a-f]{8}-[0-9a-f]{4}-[1-8][0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}$/i,
    );
    expect(
      await stub.sendMcpCommand(
        "user-b",
        "mcp-client:test-client",
        granted!.lease_id,
        { kind: "advance_frames", frames: 10 },
      ),
    ).toBeNull();

    expect(await stub.revokeMcpLease("user-a", "mcp-client:test-client")).toBe(true);
    expect((await stub.getMcpSnapshot("user-a"))?.active_lease).toBe(false);
  });

  it("closes a session for its owner and rejects closure by another account", async () => {
    const created = await createSession();
    const denied = await fetchEmulator(
      `/api/emulator/sessions/${created.session.session_id}`,
      { method: "DELETE", userId: "user-b" },
    );
    expect(denied.status).toBe(404);

    const closed = await fetchEmulator(
      `/api/emulator/sessions/${created.session.session_id}`,
      { method: "DELETE", userId: "user-a" },
    );
    expect(closed.status).toBe(200);
    expect(await closed.json()).toEqual({ status: "stopped" });

    const readBack = await fetchEmulator(
      `/api/emulator/sessions/${created.session.session_id}`,
      { userId: "user-a" },
    );
    expect((await readBack.json<{ session: { status: string } }>()).session.status).toBe("stopped");
  });
});
