import { DurableObject } from "cloudflare:workers";
import type { Env } from "./env";

const SESSION_KEY = "session";
const RUNTIME_PROTOCOL = "portalbyte.runtime.v1";
const TICKET_PROTOCOL_PREFIX = "portalbyte.ticket.";

type SessionStatus =
  | "created"
  | "waiting_for_runtime"
  | "ready"
  | "running"
  | "paused"
  | "stopping"
  | "stopped"
  | "failed"
  | "expired";

interface SessionRecord {
  protocol_version: "1.0";
  session_id: string;
  owner_id: string;
  runtime: "browser";
  status: SessionStatus;
  system_id: string;
  frame_rate: number;
  created_at: string;
  updated_at: string;
  expires_at: number;
  runtime_ticket_hash: string | null;
  runtime_ticket_expires_at: number | null;
  runtime_connected: boolean;
  last_runtime_event_sequence: number;
}

export type PublicSession = Omit<
  SessionRecord,
  | "owner_id"
  | "expires_at"
  | "runtime_ticket_hash"
  | "runtime_ticket_expires_at"
  | "last_runtime_event_sequence"
> & { expires_at: string };

export class EmulatorSessionCoordinator extends DurableObject<Env> {
  constructor(ctx: DurableObjectState, env: Env) {
    super(ctx, env);
  }

  async initialize(record: Omit<SessionRecord, "runtime_connected" | "last_runtime_event_sequence">): Promise<PublicSession> {
    const existing = await this.ctx.storage.get<SessionRecord>(SESSION_KEY);
    if (existing) throw new Error("Session already exists");

    const session: SessionRecord = {
      ...record,
      runtime_connected: false,
      last_runtime_event_sequence: 0,
    };
    await this.ctx.storage.put(SESSION_KEY, session);
    await this.ctx.storage.setAlarm(session.expires_at);
    return this.toPublicSession(session);
  }

  async getForOwner(ownerId: string): Promise<PublicSession | null> {
    const session = await this.getSession();
    if (!session || session.owner_id !== ownerId) return null;
    return this.toPublicSession(session);
  }

  async issueRuntimeTicket(
    ownerId: string,
    ticketHash: string,
    ticketExpiresAt: number,
  ): Promise<boolean> {
    const session = await this.getSession();
    if (!session || session.owner_id !== ownerId || session.expires_at <= Date.now() || session.runtime_connected) return false;
    if (session.status === "stopped" || session.status === "expired" || session.status === "failed") return false;

    session.runtime_ticket_hash = ticketHash;
    session.runtime_ticket_expires_at = ticketExpiresAt;
    session.updated_at = new Date().toISOString();
    await this.ctx.storage.put(SESSION_KEY, session);
    return true;
  }

  async closeForOwner(ownerId: string): Promise<boolean> {
    const session = await this.getSession();
    if (!session || session.owner_id !== ownerId) return false;
    if (session.status === "stopped" || session.status === "expired") return true;

    session.status = "stopped";
    session.runtime_ticket_hash = null;
    session.runtime_ticket_expires_at = null;
    session.updated_at = new Date().toISOString();
    await this.ctx.storage.put(SESSION_KEY, session);
    for (const socket of this.ctx.getWebSockets("runtime")) {
      try {
        socket.close(1000, "Session closed");
      } catch {
        // A concurrently closed socket needs no further action.
      }
    }
    await this.ctx.storage.deleteAlarm();
    return true;
  }

  async fetch(request: Request): Promise<Response> {
    const url = new URL(request.url);
    if (!url.pathname.endsWith("/runtime")) {
      return new Response("Not found", { status: 404 });
    }
    if (request.method !== "GET" || request.headers.get("Upgrade")?.toLowerCase() !== "websocket") {
      return new Response("WebSocket upgrade required", { status: 426 });
    }
    if (request.headers.get("Origin") !== this.env.APP_ORIGIN) {
      return new Response("Origin not allowed", { status: 403 });
    }

    const protocols = (request.headers.get("Sec-WebSocket-Protocol") ?? "")
      .split(",")
      .map((value) => value.trim());
    const ticketProtocol = protocols.find((value) => value.startsWith(TICKET_PROTOCOL_PREFIX));
    if (!protocols.includes(RUNTIME_PROTOCOL) || !ticketProtocol) {
      return new Response("Runtime ticket required", { status: 401 });
    }

    const ticket = ticketProtocol.slice(TICKET_PROTOCOL_PREFIX.length);
    if (!/^[a-f0-9]{64}$/.test(ticket)) {
      return new Response("Invalid runtime ticket", { status: 401 });
    }

    const session = await this.getSession();
    if (!session || session.expires_at <= Date.now()) {
      return new Response("Session expired", { status: 410 });
    }
    if (session.status === "stopped" || session.status === "expired" || session.status === "failed") {
      return new Response("Session is not active", { status: 409 });
    }
    if (
      !session.runtime_ticket_hash ||
      !session.runtime_ticket_expires_at ||
      session.runtime_ticket_expires_at <= Date.now()
    ) {
      return new Response("Runtime ticket expired", { status: 401 });
    }
    if (session.runtime_connected || this.ctx.getWebSockets("runtime").length > 0) {
      return new Response("A browser runtime is already connected", { status: 409 });
    }

    const suppliedHash = await this.hashTicket(ticket);
    if (!this.constantTimeEqual(suppliedHash, session.runtime_ticket_hash)) {
      return new Response("Invalid runtime ticket", { status: 401 });
    }

    // Consume the one-time ticket before accepting the socket. Reconnects require
    // an authenticated call to issueRuntimeTicket() for a fresh short-lived ticket.
    session.runtime_ticket_hash = null;
    session.runtime_ticket_expires_at = null;
    session.runtime_connected = true;
    session.updated_at = new Date().toISOString();
    await this.ctx.storage.put(SESSION_KEY, session);

    const pair = new WebSocketPair();
    const [client, server] = Object.values(pair);
    server.serializeAttachment({ role: "runtime", session_id: session.session_id });
    this.ctx.acceptWebSocket(server, ["runtime"]);

    return new Response(null, {
      status: 101,
      webSocket: client,
      headers: { "Sec-WebSocket-Protocol": RUNTIME_PROTOCOL },
    });
  }

  async webSocketMessage(socket: WebSocket, message: string | ArrayBuffer): Promise<void> {
    const attachment = socket.deserializeAttachment() as { role?: string; session_id?: string } | null;
    if (attachment?.role !== "runtime") {
      socket.close(1008, "Unknown connection role");
      return;
    }

    const raw = typeof message === "string"
      ? message
      : new TextDecoder().decode(message);
    if (raw.length > 64 * 1024) {
      socket.close(1009, "Message too large");
      return;
    }

    let envelope: {
      protocol_version?: string;
      message_type?: string;
      event_id?: string;
      session_id?: string;
      sequence?: number;
      occurred_at?: string;
      event?: {
        kind?: string;
        status?: SessionStatus;
        runtime?: string;
        code?: string;
        message?: string;
        retryable?: boolean;
        reason?: string;
      };
    };
    try {
      envelope = JSON.parse(raw);
    } catch {
      socket.close(1007, "Invalid JSON");
      return;
    }

    if (
      envelope.protocol_version !== "1.0" ||
      envelope.message_type !== "event" ||
      envelope.session_id !== attachment.session_id ||
      !/^[0-9a-f]{8}-[0-9a-f]{4}-[1-8][0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}$/i.test(envelope.event_id ?? "") ||
      !Number.isFinite(Date.parse(envelope.occurred_at ?? "")) ||
      !Number.isSafeInteger(envelope.sequence) ||
      !envelope.event ||
      !["runtime.ready", "session.status", "runtime.error", "session.closed"].includes(envelope.event.kind ?? "") ||
      (envelope.event.kind === "runtime.ready" && envelope.event.runtime !== "browser") ||
      (envelope.event.kind === "session.status" && !["created", "waiting_for_runtime", "ready", "running", "paused", "stopping", "stopped", "failed", "expired"].includes(envelope.event.status ?? "")) ||
      (envelope.event.kind === "runtime.error" && (typeof envelope.event.code !== "string" || typeof envelope.event.message !== "string" || typeof envelope.event.retryable !== "boolean")) ||
      (envelope.event.kind === "session.closed" && typeof envelope.event.reason !== "string")
    ) {
      socket.close(1008, "Invalid runtime event");
      return;
    }

    const session = await this.getSession();
    if (!session || session.session_id !== attachment.session_id) {
      socket.close(1008, "Unknown session");
      return;
    }
    if (envelope.sequence! <= session.last_runtime_event_sequence) {
      socket.close(1008, "Out-of-order runtime event");
      return;
    }

    session.last_runtime_event_sequence = envelope.sequence!;
    session.updated_at = new Date().toISOString();
    switch (envelope.event.kind) {
      case "runtime.ready":
        session.status = "ready";
        break;
      case "session.status":
        if (envelope.event.status && ["running", "paused", "stopping", "stopped", "failed"].includes(envelope.event.status)) {
          session.status = envelope.event.status;
        }
        break;
      case "runtime.error":
        session.status = "failed";
        break;
      case "session.closed":
        session.status = "stopped";
        session.runtime_connected = false;
        break;
    }
    await this.ctx.storage.put(SESSION_KEY, session);
  }

  async webSocketClose(socket: WebSocket): Promise<void> {
    const attachment = socket.deserializeAttachment() as { role?: string; session_id?: string } | null;
    if (attachment?.role !== "runtime") return;
    const session = await this.getSession();
    if (!session || session.session_id !== attachment.session_id || !session.runtime_connected) return;

    session.runtime_connected = false;
    if (!["stopped", "expired", "failed"].includes(session.status)) {
      session.status = "waiting_for_runtime";
    }
    session.updated_at = new Date().toISOString();
    await this.ctx.storage.put(SESSION_KEY, session);
  }

  async webSocketError(socket: WebSocket): Promise<void> {
    try {
      socket.close(1011, "Runtime socket error");
    } catch {
      // The socket may already be closed.
    }
  }

  async alarm(): Promise<void> {
    const session = await this.getSession();
    if (!session || session.expires_at > Date.now()) return;
    session.status = "expired";
    session.runtime_connected = false;
    session.runtime_ticket_hash = null;
    session.runtime_ticket_expires_at = null;
    session.updated_at = new Date().toISOString();
    await this.ctx.storage.put(SESSION_KEY, session);
    for (const socket of this.ctx.getWebSockets("runtime")) {
      try {
        socket.close(4000, "Session expired");
      } catch {
        // Ignore sockets that closed concurrently.
      }
    }
  }

  private async getSession(): Promise<SessionRecord | undefined> {
    return this.ctx.storage.get<SessionRecord>(SESSION_KEY);
  }

  private toPublicSession(session: SessionRecord): PublicSession {
    const {
      owner_id: _ownerId,
      runtime_ticket_hash: _ticketHash,
      runtime_ticket_expires_at: _ticketExpiresAt,
      last_runtime_event_sequence: _sequence,
      expires_at,
      ...publicSession
    } = session;
    return { ...publicSession, expires_at: new Date(expires_at).toISOString() };
  }

  private async hashTicket(ticket: string): Promise<string> {
    const digest = await crypto.subtle.digest("SHA-256", new TextEncoder().encode(ticket));
    return Array.from(new Uint8Array(digest), (byte) => byte.toString(16).padStart(2, "0")).join("");
  }

  private constantTimeEqual(left: string, right: string): boolean {
    if (left.length !== right.length) return false;
    let difference = 0;
    for (let index = 0; index < left.length; index++) {
      difference |= left.charCodeAt(index) ^ right.charCodeAt(index);
    }
    return difference === 0;
  }
}
