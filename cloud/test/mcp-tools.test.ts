import { env } from "cloudflare:workers";
import { createMcpHandler } from "agents/mcp/server";
import { beforeEach, describe, expect, it, vi } from "vitest";
import { createApp } from "../src/index";
import { CATALOG } from "../src/catalog";
import { createServer, principalFromClaims, TOOL_SCOPES } from "../src/mcp";

const SYSTEMS_SCOPE = "portalbyte:systems:read";
const READ_SCOPE = "portalbyte:sessions:read";
const CONTROL_SCOPE = "portalbyte:sessions:control";
const ALL_SCOPES = [SYSTEMS_SCOPE, READ_SCOPE, CONTROL_SCOPE];

type ToolResult = {
  isError?: boolean;
  content: Array<{ type: string; text?: string; data?: string; mimeType?: string }>;
  _meta?: Record<string, unknown>;
};

function principal(userId: string, scopes: string[], clientId = "client-1") {
  return principalFromClaims({ sub: userId, client_id: clientId, scope: scopes.join(" ") });
}

async function rpc(who: ReturnType<typeof principal>, method: string, params: unknown) {
  // Protocol revision 2026-07-28 is stateless: every request carries its own envelope.
  const envelope = {
    _meta: {
      "io.modelcontextprotocol/protocolVersion": "2026-07-28",
      "io.modelcontextprotocol/clientCapabilities": {},
    },
  };
  const body = { jsonrpc: "2.0", id: 1, method, params: { ...(params as object), ...envelope } };
  const handler = createMcpHandler(() => createServer(env, who), { route: "/mcp", legacy: "stateless" });
  const response = await handler.fetch(
    new Request("https://mcp.test/mcp", {
      method: "POST",
      headers: {
        "Content-Type": "application/json",
        Accept: "application/json, text/event-stream",
        "MCP-Protocol-Version": "2026-07-28",
        "Mcp-Method": method,
        ...(method === "tools/call" ? { "Mcp-Name": (params as { name: string }).name } : {}),
      },
      body: JSON.stringify(body),
    }),
    {
      authInfo: { token: "test", clientId: "client-1", scopes: [...who.scopes] },
      parsedBody: body,
    },
  );
  const text = await response.text();
  const payload = text.trimStart().startsWith("{")
    ? text
    : (text.split("\n").find((line) => line.startsWith("data:")) ?? "data: {}").slice(5);
  return JSON.parse(payload) as { result?: any; error?: { code: number; message: string } };
}

async function callTool(
  who: ReturnType<typeof principal>,
  name: string,
  args: Record<string, unknown> = {},
): Promise<ToolResult> {
  const reply = await rpc(who, "tools/call", { name, arguments: args });
  if (reply.error) {
    // Schema validation failures surface as protocol errors; normalise to a tool error.
    return { isError: true, content: [{ type: "text", text: reply.error.message }] };
  }
  return reply.result as ToolResult;
}

const textOf = (result: ToolResult) => result.content.find((item) => item.type === "text")?.text ?? "";
const jsonOf = (result: ToolResult) => JSON.parse(textOf(result));

// --- Session fixtures (same approach as emulator.test.ts) --------------------------------

const getSessionMock = vi.fn();
const sessionApp = createApp(() => ({ api: { getSession: getSessionMock }, handler: vi.fn() }) as never);

async function createExposedSession(userId = "user-a", systemId = "chip8") {
  const created = await sessionApp.fetch(
    new Request(new URL("/api/emulator/sessions", env.APP_ORIGIN), {
      method: "POST",
      headers: {
        Origin: env.APP_ORIGIN,
        "x-test-user-id": userId,
        "Content-Type": "application/json",
      },
      body: JSON.stringify({ system_id: systemId }),
    }),
    env,
  );
  expect(created.status).toBe(201);
  const body = await created.json<{
    session: { session_id: string };
    runtime_ticket: string;
    runtime_websocket_path: string;
  }>();
  const upgraded = await sessionApp.fetch(
    new Request(new URL(body.runtime_websocket_path, env.APP_ORIGIN), {
      headers: {
        Upgrade: "websocket",
        Origin: env.APP_ORIGIN,
        "Sec-WebSocket-Protocol": `portalbyte.runtime.v1, portalbyte.ticket.${body.runtime_ticket}`,
      },
    }),
    env,
  );
  expect(upgraded.status).toBe(101);
  return body.session.session_id;
}

async function createUnconnectedSession(userId = "user-a") {
  const created = await sessionApp.fetch(
    new Request(new URL("/api/emulator/sessions", env.APP_ORIGIN), {
      method: "POST",
      headers: { Origin: env.APP_ORIGIN, "x-test-user-id": userId, "Content-Type": "application/json" },
      body: JSON.stringify({ system_id: "chip8" }),
    }),
    env,
  );
  return (await created.json<{ session: { session_id: string } }>()).session.session_id;
}

beforeEach(() => {
  getSessionMock.mockImplementation(async ({ headers }: { headers: Headers }) => {
    const userId = headers.get("x-test-user-id");
    return userId ? { user: { id: userId } } : null;
  });
});

// --- Tests ------------------------------------------------------------------------------

describe("MCP tool surface", () => {
  it("publishes an OAuth security scheme matching the scope of every tool", async () => {
    const reply = await rpc(principal("user-a", ALL_SCOPES), "tools/list", {});
    const tools = reply.result.tools as Array<{
      name: string;
      inputSchema: { properties?: Record<string, unknown> };
      _meta?: { securitySchemes?: Array<{ type: string; scopes: string[] }> };
    }>;
    expect(tools.map((tool) => tool.name).sort()).toEqual(Object.keys(TOOL_SCOPES).sort());
    for (const tool of tools) {
      expect(tool._meta?.securitySchemes).toEqual([{ type: "oauth2", scopes: [TOOL_SCOPES[tool.name]] }]);
    }
  });

  it("never accepts identity, ownership or scopes as tool arguments", async () => {
    const reply = await rpc(principal("user-a", ALL_SCOPES), "tools/list", {});
    const forbidden = ["user_id", "owner_id", "controller_id", "client_id", "scope", "scopes", "sub"];
    for (const tool of reply.result.tools as Array<{ name: string; inputSchema: { properties?: object } }>) {
      const properties = Object.keys(tool.inputSchema.properties ?? {});
      expect(properties.filter((name) => forbidden.includes(name)), tool.name).toEqual([]);
    }
  });
});

describe("per-tool scope enforcement", () => {
  const sessionId = "11111111-1111-4111-8111-111111111111";
  const lease = "22222222-2222-4222-8222-222222222222";
  const argsFor: Record<string, Record<string, unknown>> = {
    list_systems: {},
    get_system_info: { system_id: "chip8" },
    get_session_status: { session_id: sessionId },
    read_runtime_events: { session_id: sessionId },
    connect_to_session: { session_id: sessionId },
    renew_control_lease: { session_id: sessionId, lease_id: lease },
    press_button: { session_id: sessionId, action_id: "0", lease_id: lease },
    advance_frames: { session_id: sessionId, frames: 1, lease_id: lease },
    set_paused: { session_id: sessionId, paused: true, lease_id: lease },
    get_screenshot: { session_id: sessionId, lease_id: lease },
    disconnect_from_session: { session_id: sessionId },
  };

  it("covers every tool", () => {
    expect(Object.keys(argsFor).sort()).toEqual(Object.keys(TOOL_SCOPES).sort());
  });

  it.each(Object.entries(TOOL_SCOPES))(
    "%s demands %s and answers with a step-up challenge",
    async (tool, requiredScope) => {
      const others = ALL_SCOPES.filter((scope) => scope !== requiredScope);
      const denied = await callTool(principal("user-a", others), tool, argsFor[tool]);
      expect(denied.isError).toBe(true);
      expect(textOf(denied)).toContain(requiredScope);
      const challenge = (denied._meta?.["mcp/www_authenticate"] as string[] | undefined)?.[0] ?? "";
      expect(challenge).toContain('error="insufficient_scope"');
      expect(challenge).toContain(`scope="${requiredScope}"`);
      expect(challenge).toContain("resource_metadata=");
    },
  );

  it("does not infer control from read access", async () => {
    const denied = await callTool(principal("user-a", [SYSTEMS_SCOPE, READ_SCOPE]), "connect_to_session", {
      session_id: sessionId,
    });
    expect(denied.isError).toBe(true);
    expect((denied._meta?.["mcp/www_authenticate"] as string[])[0]).toContain(CONTROL_SCOPE);
  });
});

describe("catalogue tools", () => {
  it("lists every supported system with its actions and labels", async () => {
    const result = await callTool(principal("user-a", [SYSTEMS_SCOPE]), "list_systems");
    expect(result.isError).toBeFalsy();
    const systems = jsonOf(result) as typeof CATALOG;
    expect(systems.map((system) => system.id).sort()).toEqual(
      ["atari2600", "chip8", "gba", "gamegear", "gameboy", "mastersystem", "megadrive", "nds", "nes"].sort(),
    );
    const masterSystem = systems.find((system) => system.id === "mastersystem")!;
    expect(masterSystem.action_labels.START).toBe("Pause");
  });

  it("reports unknown systems as tool errors", async () => {
    const result = await callTool(principal("user-a", [SYSTEMS_SCOPE]), "get_system_info", {
      system_id: "virtualboy",
    });
    expect(result.isError).toBe(true);
    expect(textOf(result)).toContain("virtualboy");
  });
});

describe("session tools", () => {
  const owner = () => principal("user-a", ALL_SCOPES);

  it("hides sessions from other accounts", async () => {
    const sessionId = await createExposedSession("user-a");
    const stranger = await callTool(principal("user-b", ALL_SCOPES), "get_session_status", {
      session_id: sessionId,
    });
    expect(stranger.isError).toBe(true);
    expect(textOf(stranger)).toMatch(/not found or not owned/i);

    const mine = await callTool(owner(), "get_session_status", { session_id: sessionId });
    expect(mine.isError).toBeFalsy();
    expect(jsonOf(mine)).toMatchObject({ session_id: sessionId, runtime_connected: true });
  });

  it("refuses malformed session identifiers", async () => {
    const result = await callTool(owner(), "get_session_status", { session_id: "not-a-uuid" });
    expect(result.isError).toBe(true);
  });

  it("refuses to take control before the owner exposes the browser runtime", async () => {
    const sessionId = await createUnconnectedSession("user-a");
    const result = await callTool(owner(), "connect_to_session", { session_id: sessionId });
    expect(result.isError).toBe(true);
    expect(textOf(result)).toMatch(/runtime is not connected/i);
  });

  it("runs the lease lifecycle and enforces lease ownership and bounds", async () => {
    const sessionId = await createExposedSession("user-a");

    const connected = await callTool(owner(), "connect_to_session", { session_id: sessionId });
    expect(connected.isError).toBeFalsy();
    const { lease } = jsonOf(connected) as { lease: { lease_id: string; controller_id: string } };
    expect(lease.controller_id).toBe("mcp-client:client-1");

    // A second control request, even from another client of the owner, cannot steal the lease.
    const stolen = await callTool(principal("user-a", ALL_SCOPES, "client-2"), "connect_to_session", {
      session_id: sessionId,
    });
    expect(stolen.isError).toBe(true);

    const pressed = await callTool(owner(), "press_button", {
      session_id: sessionId,
      action_id: "5",
      lease_id: lease.lease_id,
    });
    expect(pressed.isError).toBeFalsy();
    expect(jsonOf(pressed)).toMatchObject({ status: "sent", action_id: "5", pressed: true });

    const wrongLease = await callTool(owner(), "press_button", {
      session_id: sessionId,
      action_id: "5",
      lease_id: "33333333-3333-4333-8333-333333333333",
    });
    expect(wrongLease.isError).toBe(true);

    const otherClient = await callTool(principal("user-a", ALL_SCOPES, "client-2"), "advance_frames", {
      session_id: sessionId,
      frames: 3,
      lease_id: lease.lease_id,
    });
    expect(otherClient.isError).toBe(true);

    const undeclared = await callTool(owner(), "press_button", {
      session_id: sessionId,
      action_id: "RIGHT",
      lease_id: lease.lease_id,
    });
    expect(undeclared.isError).toBe(true);
    expect(textOf(undeclared)).toContain("not available for chip8");

    for (const frames of [0, 301, 1.5]) {
      const rejected = await callTool(owner(), "advance_frames", {
        session_id: sessionId,
        frames,
        lease_id: lease.lease_id,
      });
      expect(rejected.isError, `frames=${frames}`).toBe(true);
    }
    const advanced = await callTool(owner(), "advance_frames", {
      session_id: sessionId,
      frames: 300,
      lease_id: lease.lease_id,
    });
    expect(advanced.isError).toBeFalsy();

    const renewed = await callTool(owner(), "renew_control_lease", {
      session_id: sessionId,
      lease_id: lease.lease_id,
    });
    expect(renewed.isError).toBeFalsy();

    const paused = await callTool(owner(), "set_paused", {
      session_id: sessionId,
      paused: true,
      lease_id: lease.lease_id,
    });
    expect(paused.isError).toBeFalsy();

    const events = await callTool(owner(), "read_runtime_events", { session_id: sessionId });
    expect(events.isError).toBeFalsy();

    const released = await callTool(owner(), "disconnect_from_session", { session_id: sessionId });
    expect(jsonOf(released)).toEqual({ status: "disconnected" });

    const afterRelease = await callTool(owner(), "press_button", {
      session_id: sessionId,
      action_id: "5",
      lease_id: lease.lease_id,
    });
    expect(afterRelease.isError).toBe(true);
  });

  it("times out cleanly when the browser never answers a screenshot request", async () => {
    const sessionId = await createExposedSession("user-a");
    const { lease } = jsonOf(await callTool(owner(), "connect_to_session", { session_id: sessionId })) as {
      lease: { lease_id: string };
    };
    const result = await callTool(owner(), "get_screenshot", {
      session_id: sessionId,
      lease_id: lease.lease_id,
      timeout_seconds: 1,
    });
    expect(result.isError).toBe(true);
    expect(textOf(result)).toMatch(/timed out/i);
  }, 15_000);
});


describe("2025-era (legacy) MCP clients", () => {
  async function legacyRpc(who: ReturnType<typeof principal>, method: string, params: unknown, version?: string) {
    const body = { jsonrpc: "2.0", id: 1, method, params };
    const handler = createMcpHandler(() => createServer(env, who), { route: "/mcp", legacy: "stateless" });
    const response = await handler.fetch(
      new Request("https://mcp.test/mcp", {
        method: "POST",
        headers: {
          "Content-Type": "application/json",
          Accept: "application/json, text/event-stream",
          ...(version ? { "MCP-Protocol-Version": version } : {}),
        },
        body: JSON.stringify(body),
      }),
      { authInfo: { token: "test", clientId: "client-1", scopes: [...who.scopes] }, parsedBody: body },
    );
    const text = await response.text();
    const payload = text.trimStart().startsWith("{")
      ? text
      : (text.split("\n").find((line) => line.startsWith("data:")) ?? "data: {}").slice(5);
    return { status: response.status, body: JSON.parse(payload) as { result?: any; error?: unknown } };
  }

  it("answers the 2025-11-25 initialize handshake without creating a session", async () => {
    const reply = await legacyRpc(principal("user-a", ALL_SCOPES), "initialize", {
      protocolVersion: "2025-11-25",
      capabilities: {},
      clientInfo: { name: "legacy-client", version: "1.0" },
    });
    expect(reply.status).toBe(200);
    expect(reply.body.result.serverInfo.name).toBe("PortalByte");
  });

  it("serves tool calls from clients that never send the 2026 envelope", async () => {
    const who = principal("user-a", [SYSTEMS_SCOPE]);
    const list = await legacyRpc(who, "tools/list", {}, "2025-11-25");
    expect(list.body.result.tools.map((tool: { name: string }) => tool.name)).toContain("list_systems");

    const call = await legacyRpc(who, "tools/call", { name: "get_system_info", arguments: { system_id: "nes" } }, "2025-11-25");
    expect(JSON.parse(call.body.result.content[0].text).id).toBe("nes");
  });

  it("enforces scopes for legacy clients too", async () => {
    const denied = await legacyRpc(
      principal("user-a", [SYSTEMS_SCOPE]),
      "tools/call",
      { name: "connect_to_session", arguments: { session_id: "11111111-1111-4111-8111-111111111111" } },
      "2025-11-25",
    );
    expect(denied.body.result.isError).toBe(true);
    expect(denied.body.result._meta["mcp/www_authenticate"][0]).toContain('error="insufficient_scope"');
  });
});
