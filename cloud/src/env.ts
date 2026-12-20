import type { EmulatorSessionCoordinator } from "./emulator-session";

export interface Env {
  DB: D1Database;
  EMULATOR_SESSIONS: DurableObjectNamespace<EmulatorSessionCoordinator>;
  BETTER_AUTH_SECRET: string;
  BETTER_AUTH_URL: string;
  GOOGLE_CLIENT_ID: string;
  GOOGLE_CLIENT_SECRET: string;
  APP_ORIGIN: string;
  /** Canonical HTTPS URL identifying the protected MCP resource, including /mcp. */
  MCP_RESOURCE_URL: string;
}
