import { McpServer } from "@modelcontextprotocol/server";
import { requireMcpAuth } from "@better-auth/mcp";
import { createMcpHandler } from "agents/mcp/server";
import { z } from "zod";
import type { Env } from "./env";
import { createAuth } from "./auth";

const SYSTEMS = [
  { id: "chip8", name: "CHIP-8", description: "CHIP-8 virtual machine with a 16-key hexadecimal keypad and a 64x32 monochrome display.", frame_rate_hz: 60, extensions: [".ch8"], actions: [..."0123456789ABCDEF"] },
  { id: "atari2600", name: "Atari 2600", description: "Atari 2600 console with a single-button joystick and console switches.", frame_rate_hz: 59.92, extensions: [".a26", ".bin"], actions: ["RIGHT", "LEFT", "DOWN", "UP", "FIRE", "RESET", "SELECT"] },
  { id: "gameboy", name: "Game Boy", description: "Nintendo Game Boy (Game Boy Color ROMs included) with a 160x144 screen.", frame_rate_hz: 59.7275, extensions: [".gb", ".gbc"], actions: ["RIGHT", "LEFT", "UP", "DOWN", "A", "B", "SELECT", "START"] },
  { id: "nes", name: "NES", description: "Nintendo Entertainment System with a 256x240 picture and 8:7 pixels.", frame_rate_hz: 60.0988, extensions: [".nes"], actions: ["RIGHT", "LEFT", "UP", "DOWN", "A", "B", "SELECT", "START"] },
  { id: "mastersystem", name: "Master System", description: "Sega Master System with two action buttons. START is the console's Pause button.", frame_rate_hz: 59.92, extensions: [".sms"], actions: ["RIGHT", "LEFT", "UP", "DOWN", "A", "B", "START"] },
  { id: "megadrive", name: "Sega Mega Drive", description: "Sega Mega Drive / Genesis with a six-button pad.", frame_rate_hz: 59.92, extensions: [".md", ".gen", ".bin", ".smd"], actions: ["RIGHT", "LEFT", "UP", "DOWN", "A", "B", "C", "START", "X", "Y", "Z", "MODE"] },
  { id: "gamegear", name: "Game Gear", description: "Sega Game Gear handheld with a 160x144 visible screen.", frame_rate_hz: 59.92, extensions: [".gg"], actions: ["RIGHT", "LEFT", "UP", "DOWN", "A", "B", "START"] },
] as const;

const SYSTEMS_SCOPE = "portalbyte:systems:read";
const SESSIONS_READ_SCOPE = "portalbyte:sessions:read";
const SESSIONS_CONTROL_SCOPE = "portalbyte:sessions:control";
const SESSION_ID_PATTERN = /^[0-9a-f]{8}-[0-9a-f]{4}-[1-8][0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}$/i;

const TOOL_SCOPES: Record<string, string> = {
  list_systems: SYSTEMS_SCOPE,
  get_system_info: SYSTEMS_SCOPE,
  get_session_status: SESSIONS_READ_SCOPE,
  read_runtime_events: SESSIONS_READ_SCOPE,
  connect_to_session: SESSIONS_CONTROL_SCOPE,
  renew_control_lease: SESSIONS_CONTROL_SCOPE,
  press_button: SESSIONS_CONTROL_SCOPE,
  advance_frames: SESSIONS_CONTROL_SCOPE,
  set_paused: SESSIONS_CONTROL_SCOPE,
  get_screenshot: SESSIONS_CONTROL_SCOPE,
  disconnect_from_session: SESSIONS_CONTROL_SCOPE,
};


type AccessClaims = {
  sub?: unknown;
  client_id?: unknown;
  scope?: unknown;
  scopes?: unknown;
};

type Principal = {
  userId: string;
  controllerId: string;
  scopes: Set<string>;
};

function principalFromClaims(claims: AccessClaims): Principal {
  if (typeof claims.sub !== "string" || !claims.sub) {
    throw new Error("The access token has no subject.");
  }
  if (typeof claims.client_id !== "string" || !claims.client_id) {
    throw new Error("The access token has no OAuth client identity.");
  }
  const rawScopes = typeof claims.scope === "string"
    ? claims.scope.split(/\s+/).filter(Boolean)
    : Array.isArray(claims.scopes)
      ? claims.scopes.filter((scope): scope is string => typeof scope === "string")
      : [];
  return {
    userId: claims.sub,
    controllerId: `mcp-client:${claims.client_id}`,
    scopes: new Set(rawScopes),
  };
}

class MissingScopeError extends Error {
  constructor(readonly scope: string) {
    super(`This operation requires the ${scope} OAuth scope. Re-authorize PortalByte with this permission.`);
    this.name = "MissingScopeError";
  }
}

function requireScope(principal: Principal, scope: string): void {
  if (!principal.scopes.has(scope)) {
    throw new MissingScopeError(scope);
  }
}

function jsonResult(value: unknown) {
  return {
    content: [{ type: "text" as const, text: JSON.stringify(value, null, 2) }],
  };
}

function sessionStub(env: Env, sessionId: string) {
  if (!SESSION_ID_PATTERN.test(sessionId)) {
    throw new Error("session_id must be a valid UUID.");
  }
  return env.EMULATOR_SESSIONS.getByName(sessionId);
}

async function ownedSnapshot(env: Env, principal: Principal, sessionId: string) {
  const snapshot = await sessionStub(env, sessionId).getMcpSnapshot(principal.userId);
  if (!snapshot) throw new Error("Session not found or not owned by the authenticated account.");
  return snapshot;
}

function encodeBase64(bytes: ArrayBuffer): string {
  const data = new Uint8Array(bytes);
  let binary = "";
  const chunkSize = 0x8000;
  for (let offset = 0; offset < data.length; offset += chunkSize) {
    binary += String.fromCharCode(...data.subarray(offset, Math.min(offset + chunkSize, data.length)));
  }
  return btoa(binary);
}

function createServer(env: Env, principal: Principal): McpServer {
  const server = new McpServer({
    name: "PortalByte",
    version: "1.0.0",
  });

  // Attach OpenAI's per-tool OAuth declaration and return MCP step-up challenges
  // when a valid token lacks the scope required by a specific tool.
  const registerTool = server.registerTool.bind(server) as unknown as (
    name: string,
    config: Record<string, unknown>,
    handler: (...args: unknown[]) => unknown,
  ) => unknown;
  server.registerTool = ((name: string, config: Record<string, unknown>, handler: (...args: unknown[]) => unknown) => {
    const scope = TOOL_SCOPES[name];
    const existingMeta = typeof config._meta === "object" && config._meta !== null
      ? config._meta as Record<string, unknown>
      : {};
    return registerTool(
      name,
      {
        ...config,
        _meta: {
          ...existingMeta,
          securitySchemes: scope
            ? [{ type: "oauth2", scopes: [scope] }]
            : [],
        },
      },
      async (...args: unknown[]) => {
        try {
          return await handler(...args);
        } catch (error) {
          if (!(error instanceof MissingScopeError)) throw error;
          const resourceMetadataUrl = new URL(
            "/.well-known/oauth-protected-resource",
            new URL(env.MCP_RESOURCE_URL).origin,
          ).toString();
          const challenge =
            `Bearer resource_metadata="${resourceMetadataUrl}", error="insufficient_scope", scope="${error.scope}", error_description="Additional PortalByte permission is required"`;
          return {
            content: [{ type: "text" as const, text: error.message }],
            isError: true,
            _meta: { "mcp/www_authenticate": [challenge] },
          };
        }
      },
    );
  }) as typeof server.registerTool;

  server.registerTool(
    "list_systems",
    {
      description: "List emulator systems supported by PortalByte, including their input actions.",
      inputSchema: z.object({}),
    },
    async () => {
      requireScope(principal, SYSTEMS_SCOPE);
      return jsonResult(SYSTEMS);
    },
  );

  server.registerTool(
    "get_system_info",
    {
      description: "Get metadata and declared controls for one supported emulator system.",
      inputSchema: z.object({ system_id: z.string().min(1).max(64) }),
    },
    async ({ system_id }) => {
      requireScope(principal, SYSTEMS_SCOPE);
      const system = SYSTEMS.find((item) => item.id === system_id);
      if (!system) throw new Error(`Unsupported emulator system: ${system_id}.`);
      return jsonResult(system);
    },
  );

  server.registerTool(
    "get_session_status",
    {
      description: "Read the status of a browser emulator session explicitly exposed by its owner.",
      inputSchema: z.object({ session_id: z.string().uuid() }),
    },
    async ({ session_id }) => {
      requireScope(principal, SESSIONS_READ_SCOPE);
      const snapshot = await ownedSnapshot(env, principal, session_id);
      return jsonResult({
        ...snapshot.session,
        runtime_connected: snapshot.runtime_connected,
        active_lease: snapshot.active_lease,
      });
    },
  );

  server.registerTool(
    "read_runtime_events",
    {
      description: "Read buffered runtime events after a sequence cursor for an owned browser session.",
      inputSchema: z.object({
        session_id: z.string().uuid(),
        after_sequence: z.number().int().min(0).default(0),
        limit: z.number().int().min(1).max(100).default(50),
      }),
    },
    async ({ session_id, after_sequence, limit }) => {
      requireScope(principal, SESSIONS_READ_SCOPE);
      await ownedSnapshot(env, principal, session_id);
      const result = await sessionStub(env, session_id).readMcpEvents(
        principal.userId,
        after_sequence,
        limit,
      );
      if (!result) throw new Error("Could not read runtime events for this session.");
      return jsonResult(result);
    },
  );

  server.registerTool(
    "connect_to_session",
    {
      description: "Acquire the 30-second agent control lease for a browser session the user explicitly exposed to MCP. The owner must have the game open and its browser runtime connected.",
      inputSchema: z.object({ session_id: z.string().uuid() }),
    },
    async ({ session_id }) => {
      requireScope(principal, SESSIONS_CONTROL_SCOPE);
      const snapshot = await ownedSnapshot(env, principal, session_id);
      if (!snapshot.runtime_connected) {
        throw new Error("The browser runtime is not connected. Open the game and expose the session to MCP first.");
      }
      const lease = await sessionStub(env, session_id).grantMcpLease(
        principal.userId,
        principal.controllerId,
      );
      if (!lease) throw new Error("Control is already leased or the session is not available.");
      return jsonResult({ status: "connected", lease });
    },
  );

  server.registerTool(
    "renew_control_lease",
    {
      description: "Renew this OAuth client's active 30-second agent control lease. Call periodically while controlling a game; the lease is not renewed automatically between stateless MCP requests.",
      inputSchema: z.object({
        session_id: z.string().uuid(),
        lease_id: z.string().uuid(),
      }),
    },
    async ({ session_id, lease_id }) => {
      requireScope(principal, SESSIONS_CONTROL_SCOPE);
      await ownedSnapshot(env, principal, session_id);
      const lease = await sessionStub(env, session_id).renewMcpLease(
        principal.userId,
        principal.controllerId,
        lease_id,
      );
      if (!lease) throw new Error("The control lease is missing, expired, revoked or no longer owned by this OAuth client.");
      return jsonResult({ status: "renewed", lease });
    },
  );

  server.registerTool(
    "press_button",
    {
      description: "Press or release a declared input action in the currently exposed browser session.",
      inputSchema: z.object({
        session_id: z.string().uuid(),
        action_id: z.string().min(1).max(64),
        pressed: z.boolean().default(true),
        lease_id: z.string().uuid(),
      }),
    },
    async ({ session_id, action_id, pressed, lease_id }) => {
      requireScope(principal, SESSIONS_CONTROL_SCOPE);
      const snapshot = await ownedSnapshot(env, principal, session_id);
      const system = SYSTEMS.find((item) => item.id === snapshot.session.system_id);
      if (!system || !(system.actions as readonly string[]).includes(action_id)) {
        throw new Error(`Action ${action_id} is not available for ${snapshot.session.system_id}.`);
      }
      const result = await sessionStub(env, session_id).sendMcpCommand(
        principal.userId,
        principal.controllerId,
        lease_id,
        { kind: "input", action_id, pressed },
      );
      if (!result) throw new Error("The control lease is missing, expired, revoked or the runtime is disconnected.");
      return jsonResult({ status: "sent", ...result, action_id, pressed });
    },
  );

  server.registerTool(
    "advance_frames",
    {
      description: "Advance the browser emulator by 1–300 frames.",
      inputSchema: z.object({
        session_id: z.string().uuid(),
        frames: z.number().int().min(1).max(300).default(1),
        lease_id: z.string().uuid(),
      }),
    },
    async ({ session_id, frames, lease_id }) => {
      requireScope(principal, SESSIONS_CONTROL_SCOPE);
      await ownedSnapshot(env, principal, session_id);
      const result = await sessionStub(env, session_id).sendMcpCommand(
        principal.userId,
        principal.controllerId,
        lease_id,
        { kind: "advance_frames", frames },
      );
      if (!result) throw new Error("The control lease is missing, expired, revoked or the runtime is disconnected.");
      return jsonResult({ status: "sent", ...result, frames });
    },
  );

  server.registerTool(
    "set_paused",
    {
      description: "Pause or resume the browser emulator.",
      inputSchema: z.object({
        session_id: z.string().uuid(),
        paused: z.boolean(),
        lease_id: z.string().uuid(),
      }),
    },
    async ({ session_id, paused, lease_id }) => {
      requireScope(principal, SESSIONS_CONTROL_SCOPE);
      await ownedSnapshot(env, principal, session_id);
      const result = await sessionStub(env, session_id).sendMcpCommand(
        principal.userId,
        principal.controllerId,
        lease_id,
        { kind: "set_paused", paused },
      );
      if (!result) throw new Error("The control lease is missing, expired, revoked or the runtime is disconnected.");
      return jsonResult({ status: "sent", ...result, paused });
    },
  );

  server.registerTool(
    "get_screenshot",
    {
      description: "Capture the current game screen and return it as an MCP image.",
      inputSchema: z.object({
        session_id: z.string().uuid(),
        lease_id: z.string().uuid(),
        timeout_seconds: z.number().min(1).max(15).default(10),
      }),
    },
    async ({ session_id, lease_id, timeout_seconds }) => {
      requireScope(principal, SESSIONS_CONTROL_SCOPE);
      await ownedSnapshot(env, principal, session_id);
      const stub = sessionStub(env, session_id);
      const command = await stub.sendMcpCommand(
        principal.userId,
        principal.controllerId,
        lease_id,
        { kind: "request_screenshot" },
      );
      if (!command) throw new Error("The control lease is missing, expired, revoked or a screenshot is already pending.");
      const deadline = Date.now() + timeout_seconds * 1000;
      let screenshot = null;
      while (Date.now() < deadline) {
        screenshot = await stub.getMcpScreenshot(principal.userId, command.command_id);
        if (screenshot) break;
        await new Promise((resolve) => setTimeout(resolve, 150));
      }
      if (!screenshot) throw new Error("Timed out waiting for the browser runtime screenshot.");
      return {
        content: [
          { type: "image" as const, data: encodeBase64(screenshot.bytes), mimeType: screenshot.content_type },
          { type: "text" as const, text: `Screenshot captured at frame ${screenshot.frame_number}.` },
        ],
      };
    },
  );

  server.registerTool(
    "disconnect_from_session",
    {
      description: "Release this OAuth client's agent control lease for an owned browser session.",
      inputSchema: z.object({ session_id: z.string().uuid() }),
    },
    async ({ session_id }) => {
      requireScope(principal, SESSIONS_CONTROL_SCOPE);
      const revoked = await sessionStub(env, session_id).revokeMcpLease(
        principal.userId,
        principal.controllerId,
      );
      if (!revoked) throw new Error("Session not found or not owned by the authenticated account.");
      return jsonResult({ status: "disconnected" });
    },
  );

  return server;
}

/**
 * Mount the OAuth-protected, stateless Streamable HTTP endpoint on the existing Worker.
 * The MCP SDK server is constructed per authenticated request; session ownership and
 * lease checks are repeated inside the Durable Object.
 */
export function createMcpRoute(authFactory: typeof createAuth = createAuth) {
  return async (request: Request, env: Env): Promise<Response> => {
    if (!env.MCP_RESOURCE_URL) {
      return new Response("MCP_RESOURCE_URL is not configured.", { status: 503 });
    }
    let resourceUrl: URL;
    try {
      resourceUrl = new URL(env.MCP_RESOURCE_URL);
    } catch {
      return new Response("MCP_RESOURCE_URL must be an absolute URL.", { status: 503 });
    }
    const requestUrl = new URL(request.url);
    if (
      requestUrl.origin !== resourceUrl.origin ||
      requestUrl.pathname !== resourceUrl.pathname ||
      resourceUrl.pathname !== "/mcp" ||
      resourceUrl.search || resourceUrl.hash || resourceUrl.username || resourceUrl.password ||
      (resourceUrl.protocol !== "https:" && resourceUrl.hostname !== "localhost" && resourceUrl.hostname !== "127.0.0.1")
    ) {
      return new Response("MCP request host does not match the configured resource URL.", { status: 421 });
    }
    const auth = authFactory(env);
    const protectedHandler = requireMcpAuth(
      auth,
      async (authenticatedRequest, claims) => {
        let principal: Principal;
        try {
          principal = principalFromClaims(claims as AccessClaims);
        } catch {
          return new Response("Invalid OAuth access-token claims.", { status: 401 });
        }
        const parsedBody = await authenticatedRequest.clone().json().catch(() => undefined);
        const handler = createMcpHandler(
          () => createServer(env, principal),
          { route: "/mcp", legacy: "reject" },
        );
        const authorization = authenticatedRequest.headers.get("Authorization") ?? "";
        const token = authorization.replace(/^(?:Bearer|DPoP)\\s+/i, "");
        return handler.fetch(authenticatedRequest, {
          authInfo: {
            token,
            clientId: principal.controllerId.slice("mcp-client:".length),
            scopes: [...principal.scopes],
          },
          parsedBody,
        });
      },
      { resource: env.MCP_RESOURCE_URL, challengeScopes: [SYSTEMS_SCOPE] },
    );
    return protectedHandler(request);
  };
}
