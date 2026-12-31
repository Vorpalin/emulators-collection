import { Hono } from "hono";
import { createMiddleware } from "hono/factory";
import { createAuth } from "./auth";
import type { Env } from "./env";
import type { EmulatorSessionCoordinator } from "./emulator-session";

const SESSION_TTL_MS = 60 * 60 * 1000;
const RUNTIME_TICKET_TTL_MS = 60 * 1000;
const CONTROLLER_TICKET_TTL_MS = 60 * 1000;

const SYSTEM_FRAME_RATES: Record<string, number> = {
  chip8: 60,
  atari2600: 59.92,
  gameboy: 59.7275,
  gba: 59.7275,
  nes: 60.0988,
  mastersystem: 59.92,
  gamegear: 59.92,
  megadrive: 59.92,
};

type SessionUser = { id: string };
type Variables = { userId: string };
type AuthFactory = typeof createAuth;

function createTicket(): string {
  const bytes = crypto.getRandomValues(new Uint8Array(32));
  return Array.from(bytes, (byte) => byte.toString(16).padStart(2, "0")).join("");
}

async function hashTicket(ticket: string): Promise<string> {
  const digest = await crypto.subtle.digest("SHA-256", new TextEncoder().encode(ticket));
  return Array.from(new Uint8Array(digest), (byte) => byte.toString(16).padStart(2, "0")).join("");
}

function isUuid(value: string): boolean {
  return /^[0-9a-f]{8}-[0-9a-f]{4}-[1-8][0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}$/i.test(value);
}

export function createEmulatorRoutes(authFactory: AuthFactory = createAuth) {
  const routes = new Hono<{ Bindings: Env; Variables: Variables }>();

  const authenticated = createMiddleware<{ Bindings: Env; Variables: Variables }>(
    async (context, next) => {
      const isSocketUpgrade =
        context.req.method === "GET" &&
        /(?:^|[/])sessions[/][0-9a-f-]+[\/](?:runtime|controller)$/i.test(context.req.path);

      if (!isSocketUpgrade && !["GET", "HEAD", "OPTIONS"].includes(context.req.method)) {
        if (context.req.header("Origin") !== context.env.APP_ORIGIN) {
          return context.json({ error: "Origin not allowed" }, 403);
        }
      }

      if (isSocketUpgrade) {
        await next();
        return;
      }

      const session = await authFactory(context.env).api.getSession({
        headers: context.req.raw.headers,
      });
      if (!session?.user) {
        return context.json({ error: "Authentication required" }, 401);
      }
      context.set("userId", session.user.id);
      await next();
    },
  );

  routes.use("*", authenticated);

  routes.post("/sessions", async (context) => {
    let body: unknown;
    try {
      body = await context.req.json();
    } catch {
      return context.json({ error: "Invalid JSON body" }, 400);
    }
    if (
      typeof body !== "object" ||
      body === null ||
      Array.isArray(body) ||
      Object.keys(body).length !== 1 ||
      !("system_id" in body) ||
      typeof body.system_id !== "string" ||
      !(body.system_id in SYSTEM_FRAME_RATES)
    ) {
      return context.json({ error: "Unsupported emulator system" }, 400);
    }

    const systemId = body.system_id;
    const sessionId = crypto.randomUUID();
    const now = Date.now();
    const runtimeTicket = createTicket();
    const ticketExpiresAt = now + RUNTIME_TICKET_TTL_MS;
    const stub = context.env.EMULATOR_SESSIONS.getByName(sessionId);

    try {
      const session = await stub.initialize({
        protocol_version: "1.0",
        session_id: sessionId,
        owner_id: context.get("userId"),
        runtime: "browser",
        status: "waiting_for_runtime",
        system_id: systemId,
        frame_rate: SYSTEM_FRAME_RATES[systemId],
        created_at: new Date(now).toISOString(),
        updated_at: new Date(now).toISOString(),
        expires_at: now + SESSION_TTL_MS,
        runtime_ticket_hash: await hashTicket(runtimeTicket),
        runtime_ticket_expires_at: ticketExpiresAt,
      });

      return context.json(
        {
          session,
          runtime_ticket: runtimeTicket,
          runtime_ticket_expires_at: new Date(ticketExpiresAt).toISOString(),
          runtime_websocket_path: `/api/emulator/sessions/${sessionId}/runtime`,
        },
        201,
      );
    } catch (error) {
      console.error("Could not create emulator session", error);
      return context.json({ error: "Could not create emulator session" }, 500);
    }
  });

  routes.get("/sessions/:sessionId", async (context) => {
    const sessionId = context.req.param("sessionId");
    if (!isUuid(sessionId)) return context.json({ error: "Session not found" }, 404);

    const stub = context.env.EMULATOR_SESSIONS.getByName(sessionId);
    const session = await stub.getForOwner(context.get("userId"));
    if (!session) return context.json({ error: "Session not found" }, 404);
    return context.json({ session });
  });

  routes.post("/sessions/:sessionId/runtime-ticket", async (context) => {
    const sessionId = context.req.param("sessionId");
    if (!isUuid(sessionId)) return context.json({ error: "Session not found" }, 404);

    const runtimeTicket = createTicket();
    const ticketExpiresAt = Date.now() + RUNTIME_TICKET_TTL_MS;
    const stub = context.env.EMULATOR_SESSIONS.getByName(sessionId);
    const issued = await stub.issueRuntimeTicket(
      context.get("userId"),
      await hashTicket(runtimeTicket),
      ticketExpiresAt,
    );
    if (!issued) return context.json({ error: "Session not found or inactive" }, 404);

    return context.json({
      runtime_ticket: runtimeTicket,
      runtime_ticket_expires_at: new Date(ticketExpiresAt).toISOString(),
      runtime_websocket_path: `/api/emulator/sessions/${sessionId}/runtime`,
    });
  });


  routes.post("/sessions/:sessionId/controller-ticket", async (context) => {
    const sessionId = context.req.param("sessionId");
    if (!isUuid(sessionId)) return context.json({ error: "Session not found" }, 404);
    let body: unknown;
    try {
      body = await context.req.json();
    } catch {
      return context.json({ error: "Invalid JSON body" }, 400);
    }
    if (
      typeof body !== "object" ||
      body === null ||
      Array.isArray(body) ||
      Object.keys(body).length !== 1 ||
      !("controller_id" in body) ||
      typeof body.controller_id !== "string" ||
      !/^[a-zA-Z0-9._:-]{1,128}$/.test(body.controller_id)
    ) return context.json({ error: "Invalid controller identity" }, 400);

    const ticket = createTicket();
    const expiresAt = Date.now() + CONTROLLER_TICKET_TTL_MS;
    const stub = context.env.EMULATOR_SESSIONS.getByName(sessionId);
    if (!(await stub.getForOwner(context.get("userId")))) {
      return context.json({ error: "Session not found" }, 404);
    }
    const issued = await stub.issueControllerTicket(
      context.get("userId"),
      body.controller_id,
      await hashTicket(ticket),
      expiresAt,
    );
    if (!issued) return context.json({ error: "Session unavailable or controller already connected" }, 409);
    return context.json({
      controller_ticket: ticket,
      controller_ticket_expires_at: new Date(expiresAt).toISOString(),
      controller_websocket_path: `/api/emulator/sessions/${sessionId}/controller`,
    });
  });

  routes.post("/sessions/:sessionId/control-lease", async (context) => {
    const sessionId = context.req.param("sessionId");
    if (!isUuid(sessionId)) return context.json({ error: "Session not found" }, 404);
    let body: unknown;
    try {
      body = await context.req.json();
    } catch {
      return context.json({ error: "Invalid JSON body" }, 400);
    }
    if (
      typeof body !== "object" ||
      body === null ||
      Array.isArray(body) ||
      Object.keys(body).length !== 1 ||
      !("controller_id" in body) ||
      typeof body.controller_id !== "string" ||
      !/^[a-zA-Z0-9._:-]{1,128}$/.test(body.controller_id)
    ) return context.json({ error: "Invalid controller identity" }, 400);

    const stub = context.env.EMULATOR_SESSIONS.getByName(sessionId);
    if (!(await stub.getForOwner(context.get("userId")))) {
      return context.json({ error: "Session not found" }, 404);
    }
    const lease = await stub.grantAgentLease(context.get("userId"), body.controller_id);
    if (!lease) return context.json({ error: "Controller is not connected or control is already leased" }, 409);
    return context.json({ lease });
  });

  routes.put("/sessions/:sessionId/control-lease", async (context) => {
    const sessionId = context.req.param("sessionId");
    if (!isUuid(sessionId)) return context.json({ error: "Session not found" }, 404);
    let body: unknown;
    try {
      body = await context.req.json();
    } catch {
      return context.json({ error: "Invalid JSON body" }, 400);
    }
    if (
      typeof body !== "object" ||
      body === null ||
      Array.isArray(body) ||
      Object.keys(body).length !== 2 ||
      !("controller_id" in body) ||
      !("lease_id" in body) ||
      typeof body.controller_id !== "string" ||
      !/^[a-zA-Z0-9._:-]{1,128}$/.test(body.controller_id) ||
      typeof body.lease_id !== "string" ||
      !isUuid(body.lease_id)
    ) return context.json({ error: "Invalid lease identity" }, 400);

    const stub = context.env.EMULATOR_SESSIONS.getByName(sessionId);
    if (!(await stub.getForOwner(context.get("userId")))) {
      return context.json({ error: "Session not found" }, 404);
    }
    const lease = await stub.renewAgentLease(
      context.get("userId"),
      body.controller_id,
      body.lease_id,
    );
    if (!lease) return context.json({ error: "Lease is not active or no longer owned" }, 409);
    return context.json({ lease });
  });

  routes.delete("/sessions/:sessionId/control-lease", async (context) => {
    const sessionId = context.req.param("sessionId");
    if (!isUuid(sessionId)) return context.json({ error: "Session not found" }, 404);
    const stub = context.env.EMULATOR_SESSIONS.getByName(sessionId);
    const revoked = await stub.revokeAgentLease(context.get("userId"));
    if (!revoked) return context.json({ error: "Session not found" }, 404);
    return context.json({ status: "revoked" });
  });

  routes.delete("/sessions/:sessionId", async (context) => {
    const sessionId = context.req.param("sessionId");
    if (!isUuid(sessionId)) return context.json({ error: "Session not found" }, 404);

    const stub = context.env.EMULATOR_SESSIONS.getByName(sessionId);
    const closed = await stub.closeForOwner(context.get("userId"));
    if (!closed) return context.json({ error: "Session not found" }, 404);
    return context.json({ status: "stopped" });
  });

  routes.get("/sessions/:sessionId/controller", async (context) => {
    const sessionId = context.req.param("sessionId");
    if (!isUuid(sessionId)) return context.text("Session not found", 404);
    const stub = context.env.EMULATOR_SESSIONS.getByName(sessionId);
    return stub.fetch(context.req.raw);
  });

  routes.get("/sessions/:sessionId/runtime", async (context) => {
    const sessionId = context.req.param("sessionId");
    if (!isUuid(sessionId)) return context.text("Session not found", 404);
    const stub = context.env.EMULATOR_SESSIONS.getByName(sessionId);
    return stub.fetch(context.req.raw);
  });

  return routes;
}
