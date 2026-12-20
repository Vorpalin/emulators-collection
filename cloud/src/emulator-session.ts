import { DurableObject } from "cloudflare:workers";
import type { Env } from "./env";

const SESSION_KEY = "session";
const RUNTIME_PROTOCOL = "portalbyte.runtime.v1";
const TICKET_PROTOCOL_PREFIX = "portalbyte.ticket.";
const CONTROLLER_PROTOCOL = "portalbyte.controller.v1";
const CONTROLLER_TICKET_PREFIX = "portalbyte.controller-ticket.";
const CONTROL_LEASE_TTL_MS = 30 * 1000;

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

interface ControlLeaseRecord {
  lease_id: string;
  controller_type: "agent";
  controller_id: string;
  expires_at: number;
}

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
  controller_ticket_hash: string | null;
  controller_ticket_expires_at: number | null;
  controller_ticket_controller_id: string | null;
  controller_connected: boolean;
  control_lease: ControlLeaseRecord | null;
  last_controller_command_sequence: number;
  recent_controller_command_ids: string[];
}

export type PublicSession = Omit<
  SessionRecord,
  | "owner_id"
  | "expires_at"
  | "runtime_ticket_hash"
  | "runtime_ticket_expires_at"
  | "last_runtime_event_sequence"
  | "controller_ticket_hash"
  | "controller_ticket_expires_at"
  | "controller_ticket_controller_id"
  | "last_controller_command_sequence"
  | "recent_controller_command_ids"
  | "control_lease"
> & {
  expires_at: string;
  control_lease: Omit<ControlLeaseRecord, "expires_at"> & { expires_at: string } | null;
};

export class EmulatorSessionCoordinator extends DurableObject<Env> {
  private messageQueue: Promise<void> = Promise.resolve();

  constructor(ctx: DurableObjectState, env: Env) {
    super(ctx, env);
  }

  async initialize(
    record: Omit<
      SessionRecord,
      | "runtime_connected"
      | "last_runtime_event_sequence"
      | "controller_ticket_hash"
      | "controller_ticket_expires_at"
      | "controller_ticket_controller_id"
      | "controller_connected"
      | "control_lease"
      | "last_controller_command_sequence"
      | "recent_controller_command_ids"
    >,
  ): Promise<PublicSession> {
    const existing = await this.ctx.storage.get<SessionRecord>(SESSION_KEY);
    if (existing) throw new Error("Session already exists");

    const session: SessionRecord = {
      ...record,
      runtime_connected: false,
      last_runtime_event_sequence: 0,
      controller_ticket_hash: null,
      controller_ticket_expires_at: null,
      controller_ticket_controller_id: null,
      controller_connected: false,
      control_lease: null,
      last_controller_command_sequence: 0,
      recent_controller_command_ids: [],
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


  async issueControllerTicket(
    ownerId: string,
    controllerId: string,
    ticketHash: string,
    ticketExpiresAt: number,
  ): Promise<boolean> {
    const session = await this.getSession();
    if (
      !session ||
      session.owner_id !== ownerId ||
      session.expires_at <= Date.now() ||
      !session.runtime_connected ||
      session.controller_connected ||
      ["stopped", "expired", "failed"].includes(session.status)
    ) return false;

    session.controller_ticket_hash = ticketHash;
    session.controller_ticket_expires_at = ticketExpiresAt;
    session.controller_ticket_controller_id = controllerId;
    session.updated_at = new Date().toISOString();
    await this.ctx.storage.put(SESSION_KEY, session);
    return true;
  }

  async grantAgentLease(ownerId: string, controllerId: string): Promise<{
    lease_id: string;
    session_id: string;
    controller_type: "agent";
    controller_id: string;
    expires_at: string;
  } | null> {
    const session = await this.getSession();
    if (
      !session ||
      session.owner_id !== ownerId ||
      !session.runtime_connected ||
      !session.controller_connected ||
      session.controller_ticket_controller_id !== controllerId ||
      session.expires_at <= Date.now() ||
      ["stopped", "expired", "failed"].includes(session.status)
    ) return null;

    if (session.control_lease && session.control_lease.expires_at > Date.now()) return null;

    const lease: ControlLeaseRecord = {
      lease_id: crypto.randomUUID(),
      controller_type: "agent",
      controller_id: controllerId,
      expires_at: Math.min(Date.now() + CONTROL_LEASE_TTL_MS, session.expires_at),
    };
    session.control_lease = lease;
    session.updated_at = new Date().toISOString();
    await this.ctx.storage.put(SESSION_KEY, session);
    await this.ctx.storage.setAlarm(lease.expires_at);

    this.sendToRuntime({
      message_type: "control.lease",
      session_id: session.session_id,
      lease: { ...lease, expires_at: new Date(lease.expires_at).toISOString() },
    });
    return {
      ...lease,
      session_id: session.session_id,
      expires_at: new Date(lease.expires_at).toISOString(),
    };
  }

  async renewAgentLease(
    ownerId: string,
    controllerId: string,
    leaseId: string,
  ): Promise<{
    lease_id: string;
    session_id: string;
    controller_type: "agent";
    controller_id: string;
    expires_at: string;
  } | null> {
    const session = await this.getSession();
    const current = session?.control_lease;
    if (
      !session ||
      session.owner_id !== ownerId ||
      !session.runtime_connected ||
      !session.controller_connected ||
      !current ||
      current.lease_id !== leaseId ||
      current.controller_id !== controllerId ||
      current.expires_at <= Date.now() ||
      session.expires_at <= Date.now()
    ) return null;

    current.expires_at = Math.min(Date.now() + CONTROL_LEASE_TTL_MS, session.expires_at);
    session.updated_at = new Date().toISOString();
    await this.ctx.storage.put(SESSION_KEY, session);
    await this.ctx.storage.setAlarm(current.expires_at);
    const lease = {
      ...current,
      session_id: session.session_id,
      expires_at: new Date(current.expires_at).toISOString(),
    };
    this.sendToRuntime({ message_type: "control.lease", session_id: session.session_id, lease });
    return lease;
  }

  async revokeAgentLease(ownerId: string): Promise<boolean> {
    const session = await this.getSession();
    if (!session || session.owner_id !== ownerId) return false;
    if (!session.control_lease) return true;

    const leaseId = session.control_lease.lease_id;
    session.control_lease = null;
    session.updated_at = new Date().toISOString();
    await this.ctx.storage.put(SESSION_KEY, session);
    await this.ctx.storage.setAlarm(session.expires_at);
    this.sendToRuntime({ message_type: "control.revoked", session_id: session.session_id, lease_id: leaseId });
    this.sendToController({ message_type: "control.revoked", session_id: session.session_id, lease_id: leaseId });
    return true;
  }

  /** Read-only MCP snapshot. Ownership is checked inside the Durable Object. */
  async getMcpSnapshot(ownerId: string): Promise<{
    session: PublicSession;
    runtime_connected: boolean;
    active_lease: boolean;
  } | null> {
    const session = await this.getSession();
    if (!session || session.owner_id !== ownerId || session.expires_at <= Date.now()) return null;
    return {
      session: this.toPublicSession(session),
      runtime_connected: session.runtime_connected,
      active_lease: Boolean(session.control_lease && session.control_lease.expires_at > Date.now()),
    };
  }

  /** MCP leases do not require a controller WebSocket: HTTP requests are stateless. */
  async grantMcpLease(ownerId: string, controllerId: string): Promise<{
    lease_id: string; session_id: string; controller_type: "agent";
    controller_id: string; expires_at: string;
  } | null> {
    const session = await this.getSession();
    if (
      !session || session.owner_id !== ownerId || !session.runtime_connected ||
      session.expires_at <= Date.now() ||
      ["stopped", "expired", "failed"].includes(session.status) ||
      (session.control_lease && session.control_lease.expires_at > Date.now())
    ) return null;
    if (session.control_lease) {
      const expiredLeaseId = session.control_lease.lease_id;
      session.control_lease = null;
      this.sendToRuntime({
        message_type: "control.revoked", session_id: session.session_id, lease_id: expiredLeaseId,
      });
      this.sendToController({
        message_type: "control.revoked", session_id: session.session_id, lease_id: expiredLeaseId,
      });
    }
    const lease: ControlLeaseRecord = {
      lease_id: crypto.randomUUID(),
      controller_type: "agent",
      controller_id: controllerId,
      expires_at: Math.min(Date.now() + CONTROL_LEASE_TTL_MS, session.expires_at),
    };
    session.control_lease = lease;
    session.updated_at = new Date().toISOString();
    await this.ctx.storage.put(SESSION_KEY, session);
    await this.ctx.storage.setAlarm(lease.expires_at);
    this.sendToRuntime({
      message_type: "control.lease", session_id: session.session_id,
      lease: { ...lease, expires_at: new Date(lease.expires_at).toISOString() },
    });
    return { ...lease, session_id: session.session_id, expires_at: new Date(lease.expires_at).toISOString() };
  }

  async renewMcpLease(ownerId: string, controllerId: string, leaseId: string): Promise<{
    lease_id: string; session_id: string; controller_type: "agent";
    controller_id: string; expires_at: string;
  } | null> {
    const session = await this.getSession();
    const lease = session?.control_lease;
    if (
      !session || session.owner_id !== ownerId || !lease ||
      lease.lease_id !== leaseId || lease.controller_id !== controllerId ||
      lease.expires_at <= Date.now() || session.expires_at <= Date.now() ||
      !session.runtime_connected
    ) return null;
    lease.expires_at = Math.min(Date.now() + CONTROL_LEASE_TTL_MS, session.expires_at);
    session.updated_at = new Date().toISOString();
    await this.ctx.storage.put(SESSION_KEY, session);
    await this.ctx.storage.setAlarm(lease.expires_at);
    this.sendToRuntime({
      message_type: "control.lease", session_id: session.session_id,
      lease: { ...lease, expires_at: new Date(lease.expires_at).toISOString() },
    });
    return { ...lease, session_id: session.session_id, expires_at: new Date(lease.expires_at).toISOString() };
  }

  async revokeMcpLease(ownerId: string, controllerId?: string): Promise<boolean> {
    const session = await this.getSession();
    if (!session || session.owner_id !== ownerId) return false;
    const lease = session.control_lease;
    if (!lease || (controllerId && lease.controller_id !== controllerId)) return true;
    session.control_lease = null;
    session.updated_at = new Date().toISOString();
    await this.ctx.storage.put(SESSION_KEY, session);
    await this.ctx.storage.setAlarm(session.expires_at);
    const notice = { message_type: "control.revoked", session_id: session.session_id, lease_id: lease.lease_id };
    this.sendToRuntime(notice);
    this.sendToController(notice);
    return true;
  }

  /** Send a validated command without opening a per-request controller socket. */
  async sendMcpCommand(
    ownerId: string, controllerId: string, leaseId: string,
    command: Record<string, unknown>,
  ): Promise<{ command_id: string; sequence: number } | null> {
    const session = await this.getSession();
    const lease = session?.control_lease;
    if (
      !session || session.owner_id !== ownerId || !session.runtime_connected ||
      !lease || lease.lease_id !== leaseId || lease.controller_id !== controllerId ||
      lease.expires_at <= Date.now() || session.expires_at <= Date.now() ||
      !this.isValidCommand(command) || this.ctx.getWebSockets("runtime").length === 0
    ) return null;
    if (
      command.kind === "request_screenshot" &&
      await this.ctx.storage.get<string>("mcp:screenshot:pending-request")
    ) return null;
    const commandId = crypto.randomUUID();
    const sequence = session.last_controller_command_sequence + 1;
    const envelope = {
      protocol_version: "1.0", message_type: "command", command_id: commandId,
      session_id: session.session_id, sequence, sent_at: new Date().toISOString(), command,
    };
    session.last_controller_command_sequence = sequence;
    session.recent_controller_command_ids.push(commandId);
    if (session.recent_controller_command_ids.length > 256) session.recent_controller_command_ids.shift();
    session.updated_at = new Date().toISOString();
    await this.ctx.storage.put(SESSION_KEY, session);
    if (command.kind === "request_screenshot") {
      await this.ctx.storage.put("mcp:screenshot:pending-request", commandId);
    }
    this.sendToRuntime(envelope);
    return { command_id: commandId, sequence };
  }

  /** Events are retained in a bounded per-session buffer for stateless MCP polling. */
  async readMcpEvents(ownerId: string, afterSequence = 0, limit = 50): Promise<{
    events: Array<Record<string, unknown>>;
    latest_sequence: number;
    oldest_sequence: number | null;
    truncated: boolean;
  } | null> {
    const session = await this.getSession();
    if (
      !session || session.owner_id !== ownerId ||
      !Number.isSafeInteger(afterSequence) || afterSequence < 0 ||
      !Number.isSafeInteger(limit) || limit < 1 || limit > 100
    ) return null;
    const events = await this.ctx.storage.get<Array<Record<string, unknown>>>("mcp:events") ?? [];
    const oldestSequence = events.length ? Number(events[0].sequence) : null;
    const selected = events
      .filter((item) => Number(item.sequence) > afterSequence)
      .slice(0, limit);
    const latestSequence = events.reduce(
      (max, item) => Math.max(max, Number(item.sequence) || 0),
      afterSequence,
    );
    return {
      events: selected,
      latest_sequence: latestSequence,
      oldest_sequence: oldestSequence,
      truncated: oldestSequence !== null && afterSequence < oldestSequence - 1,
    };
  }

  async getMcpScreenshot(ownerId: string, requestId: string): Promise<{
    bytes: ArrayBuffer; content_type: string; frame_number: number;
  } | null> {
    const session = await this.getSession();
    if (!session || session.owner_id !== ownerId || !this.isUuid(requestId)) return null;
    const key = "mcp:screenshot:" + requestId;
    const screenshot = await this.ctx.storage.get<{
      bytes: ArrayBuffer; content_type: string; frame_number: number;
    }>(key);
    if (!screenshot) return null;
    await this.ctx.storage.delete(key);
    const latestRequest = await this.ctx.storage.get<string>("mcp:screenshot:latest-id");
    if (latestRequest === requestId) await this.ctx.storage.delete("mcp:screenshot:latest-id");
    return screenshot;
  }

  private sendToRuntime(message: unknown): void {
    for (const socket of this.ctx.getWebSockets("runtime")) {
      try {
        socket.send(JSON.stringify(message));
      } catch {
        // A runtime that disconnected concurrently will reconnect with a fresh ticket.
      }
    }
  }

  private sendToController(message: unknown): void {
    for (const socket of this.ctx.getWebSockets("controller")) {
      try {
        socket.send(JSON.stringify(message));
      } catch {
        // A controller that disconnected concurrently will request a new ticket.
      }
    }
  }

  async closeForOwner(ownerId: string): Promise<boolean> {
    const session = await this.getSession();
    if (!session || session.owner_id !== ownerId) return false;
    if (session.status !== "expired") session.status = "stopped";
    session.runtime_ticket_hash = null;
    session.runtime_ticket_expires_at = null;
    session.controller_ticket_hash = null;
    session.controller_ticket_expires_at = null;
    session.control_lease = null;
    session.controller_connected = false;
    session.updated_at = new Date().toISOString();
    await this.ctx.storage.put(SESSION_KEY, session);
    for (const socket of [...this.ctx.getWebSockets("runtime"), ...this.ctx.getWebSockets("controller")]) {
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
    const isRuntime = url.pathname.endsWith("/runtime");
    const isController = url.pathname.endsWith("/controller");
    if (!isRuntime && !isController) return new Response("Not found", { status: 404 });
    if (request.method !== "GET" || request.headers.get("Upgrade")?.toLowerCase() !== "websocket") {
      return new Response("WebSocket upgrade required", { status: 426 });
    }
    const origin = request.headers.get("Origin");
    if (
      (isRuntime && origin !== this.env.APP_ORIGIN) ||
      (isController && origin !== null && origin !== this.env.APP_ORIGIN)
    ) {
      return new Response("Origin not allowed", { status: 403 });
    }

    const protocols = (request.headers.get("Sec-WebSocket-Protocol") ?? "")
      .split(",")
      .map((value) => value.trim());
    const protocol = isRuntime ? RUNTIME_PROTOCOL : CONTROLLER_PROTOCOL;
    const prefix = isRuntime ? TICKET_PROTOCOL_PREFIX : CONTROLLER_TICKET_PREFIX;
    const ticketProtocol = protocols.find((value) => value.startsWith(prefix));
    if (!protocols.includes(protocol) || !ticketProtocol) {
      return new Response("Connection ticket required", { status: 401 });
    }

    const ticket = ticketProtocol.slice(prefix.length);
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
    const pendingTicketHash = isRuntime
      ? session.runtime_ticket_hash
      : session.controller_ticket_hash;
    const pendingTicketExpiry = isRuntime
      ? session.runtime_ticket_expires_at
      : session.controller_ticket_expires_at;
    if (!pendingTicketHash || !pendingTicketExpiry || pendingTicketExpiry <= Date.now()) {
      return new Response("Connection ticket expired", { status: 401 });
    }
    if (isRuntime) {
      if (session.runtime_connected || this.ctx.getWebSockets("runtime").length > 0) {
        return new Response("A browser runtime is already connected", { status: 409 });
      }
      const suppliedHash = await this.hashTicket(ticket);
      if (!session.runtime_ticket_hash || !this.constantTimeEqual(suppliedHash, session.runtime_ticket_hash)) {
        return new Response("Invalid runtime ticket", { status: 401 });
      }
      session.runtime_ticket_hash = null;
      session.runtime_ticket_expires_at = null;
      session.runtime_connected = true;
    } else {
      if (session.controller_connected || this.ctx.getWebSockets("controller").length > 0) {
        return new Response("A controller is already connected", { status: 409 });
      }
      const suppliedHash = await this.hashTicket(ticket);
      if (
        !session.controller_ticket_hash ||
        !this.constantTimeEqual(suppliedHash, session.controller_ticket_hash) ||
        !session.controller_ticket_controller_id
      ) return new Response("Invalid controller ticket", { status: 401 });
      session.controller_ticket_hash = null;
      session.controller_ticket_expires_at = null;
      session.controller_connected = true;
    }
    session.updated_at = new Date().toISOString();
    await this.ctx.storage.put(SESSION_KEY, session);

    const pair = new WebSocketPair();
    const [client, server] = Object.values(pair);
    server.serializeAttachment({
      role: isRuntime ? "runtime" : "controller",
      session_id: session.session_id,
      controller_id: isController ? session.controller_ticket_controller_id : null,
    });
    this.ctx.acceptWebSocket(server, [isRuntime ? "runtime" : "controller"]);

    return new Response(null, {
      status: 101,
      webSocket: client,
      headers: { "Sec-WebSocket-Protocol": protocol },
    });
  }

  async webSocketMessage(socket: WebSocket, message: string | ArrayBuffer): Promise<void> {
    const pending = this.messageQueue.then(() => this.processWebSocketMessage(socket, message));
    this.messageQueue = pending.then(
      () => undefined,
      () => undefined,
    );
    await pending;
  }

  private async processWebSocketMessage(
    socket: WebSocket,
    message: string | ArrayBuffer,
  ): Promise<void> {
    const attachment = socket.deserializeAttachment() as {
      role?: string;
      session_id?: string;
      controller_id?: string | null;
    } | null;
    if (attachment?.role === "controller") {
      await this.handleControllerMessage(socket, message, attachment.session_id, attachment.controller_id);
      return;
    }
    if (attachment?.role !== "runtime") {
      socket.close(1008, "Unknown connection role");
      return;
    }
    if (typeof message !== "string") {
      if (message.byteLength > 4 * 1024 * 1024) {
        socket.close(1009, "Screenshot payload too large");
        return;
      }
      const session = await this.getSession();
      if (session?.control_lease && session.control_lease.expires_at > Date.now()) {
        if (await this.ctx.storage.get<string>("mcp:screenshot:pending-request")) {
          await this.ctx.storage.put("mcp:screenshot:pending", message);
        }
        for (const controller of this.ctx.getWebSockets("controller")) {
          try { controller.send(message); } catch { /* disconnected controller */ }
        }
      }
      return;
    }

    const raw = message;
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
        command_id?: string;
        action_id?: string;
        pressed?: boolean;
        frames?: number;
        frame_number?: number;
        request_id?: string;
        content_type?: string;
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
      ![
        "runtime.ready",
        "session.status",
        "command.accepted",
        "command.rejected",
        "input.applied",
        "frames.advanced",
        "screenshot.ready",
        "runtime.error",
        "session.closed",
      ].includes(envelope.event.kind ?? "") ||
      (envelope.event.kind === "runtime.ready" && envelope.event.runtime !== "browser") ||
      (envelope.event.kind === "session.status" && !["created", "waiting_for_runtime", "ready", "running", "paused", "stopping", "stopped", "failed", "expired"].includes(envelope.event.status ?? "")) ||
      (envelope.event.kind === "runtime.error" && (typeof envelope.event.code !== "string" || typeof envelope.event.message !== "string" || typeof envelope.event.retryable !== "boolean")) ||
      (envelope.event.kind === "session.closed" && typeof envelope.event.reason !== "string") ||
      (envelope.event.kind === "command.accepted" && !this.isUuid(envelope.event.command_id)) ||
      (envelope.event.kind === "command.rejected" && (!this.isUuid(envelope.event.command_id) || typeof envelope.event.code !== "string" || typeof envelope.event.message !== "string")) ||
      (envelope.event.kind === "input.applied" && (typeof envelope.event.action_id !== "string" || !/^[a-zA-Z0-9_-]{1,64}$/.test(envelope.event.action_id) || typeof envelope.event.pressed !== "boolean")) ||
      (envelope.event.kind === "frames.advanced" && (!Number.isInteger(envelope.event.frames) || envelope.event.frames! < 1 || envelope.event.frames! > 300 || !Number.isSafeInteger(envelope.event.frame_number))) ||
      (envelope.event.kind === "screenshot.ready" && (!this.isUuid(envelope.event.request_id) || !Number.isSafeInteger(envelope.event.frame_number) || !["image/png", "image/jpeg", "image/webp"].includes(envelope.event.content_type ?? "")))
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
    const retainedEvents = await this.ctx.storage.get<Array<Record<string, unknown>>>("mcp:events") ?? [];
    retainedEvents.push(JSON.parse(raw) as Record<string, unknown>);
    if (retainedEvents.length > 256) retainedEvents.splice(0, retainedEvents.length - 256);
    await this.ctx.storage.put("mcp:events", retainedEvents);
    if (envelope.event.kind === "screenshot.ready" && envelope.event.request_id) {
      const pendingRequest = await this.ctx.storage.get<string>("mcp:screenshot:pending-request");
      if (pendingRequest === envelope.event.request_id) {
        const screenshotBytes = await this.ctx.storage.get<ArrayBuffer>("mcp:screenshot:pending");
        if (screenshotBytes) {
          const previousRequest = await this.ctx.storage.get<string>("mcp:screenshot:latest-id");
          if (previousRequest) await this.ctx.storage.delete("mcp:screenshot:" + previousRequest);
          await this.ctx.storage.put("mcp:screenshot:" + envelope.event.request_id, {
            bytes: screenshotBytes,
            content_type: envelope.event.content_type,
            frame_number: envelope.event.frame_number,
          });
          await this.ctx.storage.put("mcp:screenshot:latest-id", envelope.event.request_id);
        }
        await this.ctx.storage.delete("mcp:screenshot:pending");
        await this.ctx.storage.delete("mcp:screenshot:pending-request");
      }
    }
    for (const controller of this.ctx.getWebSockets("controller")) {
      try { controller.send(raw); } catch { /* disconnected controller */ }
    }
  }

  private async handleControllerMessage(
    socket: WebSocket,
    message: string | ArrayBuffer,
    sessionId?: string,
    controllerId?: string | null,
  ): Promise<void> {
    if (typeof message !== "string" || message.length > 64 * 1024) {
      socket.close(1009, "Invalid controller message");
      return;
    }
    let envelope: {
      protocol_version?: string;
      message_type?: string;
      command_id?: string;
      session_id?: string;
      sequence?: number;
      sent_at?: string;
      command?: Record<string, unknown>;
    };
    try {
      envelope = JSON.parse(message);
    } catch {
      socket.close(1007, "Invalid JSON");
      return;
    }
    const session = await this.getSession();
    if (session && this.isUuid(envelope.command_id) && session.recent_controller_command_ids.includes(envelope.command_id)) {
      return;
    }
    const lease = session?.control_lease;
    if (
      !session ||
      session.session_id !== sessionId ||
      !lease ||
      lease.expires_at <= Date.now() ||
      lease.controller_id !== controllerId ||
      Object.keys(envelope).sort().join(",") !==
        ["command", "command_id", "message_type", "protocol_version", "sent_at", "sequence", "session_id"].sort().join(",") ||
      envelope.protocol_version !== "1.0" ||
      envelope.message_type !== "command" ||
      envelope.session_id !== sessionId ||
      !/^[0-9a-f]{8}-[0-9a-f]{4}-[1-8][0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}$/i.test(envelope.command_id ?? "") ||
      !Number.isSafeInteger(envelope.sequence) ||
      envelope.sequence !== session.last_controller_command_sequence + 1 ||
      !Number.isFinite(Date.parse(envelope.sent_at ?? "")) ||
      !envelope.command ||
      !this.isValidCommand(envelope.command) ||
      this.ctx.getWebSockets("runtime").length === 0
    ) {
      socket.send(JSON.stringify({
        message_type: "command.rejected",
        session_id: sessionId,
        command_id: envelope.command_id ?? null,
        code: "invalid_or_unauthorized_command",
      }));
      return;
    }

    session.last_controller_command_sequence = envelope.sequence!;
    session.recent_controller_command_ids.push(envelope.command_id!);
    if (session.recent_controller_command_ids.length > 256) session.recent_controller_command_ids.shift();
    session.updated_at = new Date().toISOString();
    await this.ctx.storage.put(SESSION_KEY, session);
    this.sendToRuntime(envelope);
  }

  private isValidCommand(command: Record<string, unknown>): boolean {
    const keys = Object.keys(command);
    if (command.kind === "input") {
      return keys.length === 3 &&
        typeof command.action_id === "string" &&
        /^[a-zA-Z0-9_-]{1,64}$/.test(command.action_id) &&
        typeof command.pressed === "boolean";
    }
    if (command.kind === "advance_frames") {
      return keys.length === 2 &&
        Number.isInteger(command.frames) &&
        Number(command.frames) >= 1 &&
        Number(command.frames) <= 300;
    }
    if (command.kind === "set_paused") {
      return keys.length === 2 && typeof command.paused === "boolean";
    }
    return command.kind === "request_screenshot" && keys.length === 1;
  }

  async webSocketClose(socket: WebSocket): Promise<void> {
    const attachment = socket.deserializeAttachment() as { role?: string; session_id?: string } | null;
    if (!attachment?.session_id) return;
    const session = await this.getSession();
    if (!session || session.session_id !== attachment.session_id) return;
    if (attachment?.role === "controller") {
      session.controller_connected = false;
      session.control_lease = null;
      session.updated_at = new Date().toISOString();
      await this.ctx.storage.put(SESSION_KEY, session);
      this.sendToRuntime({
        message_type: "control.revoked",
        session_id: session.session_id,
      });
      return;
    }
    if (attachment?.role !== "runtime" || !session.runtime_connected) return;

    session.runtime_connected = false;
    session.control_lease = null;
    this.sendToController({ message_type: "runtime.disconnected", session_id: session.session_id });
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
    if (!session) return;
    if (session.expires_at > Date.now()) {
      if (session.control_lease && session.control_lease.expires_at <= Date.now()) {
        const leaseId = session.control_lease.lease_id;
        session.control_lease = null;
        session.updated_at = new Date().toISOString();
        await this.ctx.storage.put(SESSION_KEY, session);
        this.sendToRuntime({ message_type: "control.revoked", session_id: session.session_id, lease_id: leaseId });
        this.sendToController({ message_type: "control.revoked", session_id: session.session_id, lease_id: leaseId });
      }
      await this.ctx.storage.setAlarm(session.expires_at);
      return;
    }
    session.status = "expired";
    session.runtime_connected = false;
    session.runtime_ticket_hash = null;
    session.runtime_ticket_expires_at = null;
    session.controller_ticket_hash = null;
    session.controller_ticket_expires_at = null;
    session.control_lease = null;
    session.controller_connected = false;
    session.updated_at = new Date().toISOString();
    await this.ctx.storage.put(SESSION_KEY, session);
    for (const socket of [...this.ctx.getWebSockets("runtime"), ...this.ctx.getWebSockets("controller")]) {
      try {
        socket.close(4000, "Session expired");
      } catch {
        // Ignore sockets that closed concurrently.
      }
    }
  }

  private async getSession(): Promise<SessionRecord | undefined> {
    const session = await this.ctx.storage.get<SessionRecord>(SESSION_KEY);
    if (!session) return undefined;
    const defaults: Partial<SessionRecord> = {
      controller_ticket_hash: null,
      controller_ticket_expires_at: null,
      controller_ticket_controller_id: null,
      controller_connected: false,
      control_lease: null,
      last_controller_command_sequence: 0,
      recent_controller_command_ids: [],
    };
    return { ...defaults, ...session } as SessionRecord;
  }

  private toPublicSession(session: SessionRecord): PublicSession {
    const {
      owner_id: _ownerId,
      runtime_ticket_hash: _ticketHash,
      runtime_ticket_expires_at: _ticketExpiresAt,
      last_runtime_event_sequence: _sequence,
      controller_ticket_hash: _controllerTicketHash,
      controller_ticket_expires_at: _controllerTicketExpiresAt,
      controller_ticket_controller_id: _controllerTicketControllerId,
      last_controller_command_sequence: _commandSequence,
      recent_controller_command_ids: _recentCommandIds,
      expires_at,
      control_lease,
      ...publicSession
    } = session;
    return {
      ...publicSession,
      control_lease: control_lease
        ? { ...control_lease, expires_at: new Date(control_lease.expires_at).toISOString() }
        : null,
      expires_at: new Date(expires_at).toISOString(),
    };
  }

  private async hashTicket(ticket: string): Promise<string> {
    const digest = await crypto.subtle.digest("SHA-256", new TextEncoder().encode(ticket));
    return Array.from(new Uint8Array(digest), (byte) => byte.toString(16).padStart(2, "0")).join("");
  }

  private isUuid(value: unknown): value is string {
    return typeof value === "string" &&
      /^[0-9a-f]{8}-[0-9a-f]{4}-[1-8][0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}$/i.test(value);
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
