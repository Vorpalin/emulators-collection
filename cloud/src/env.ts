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
  /** Optional comma-separated extra HTTPS redirect URIs allowed for dynamic MCP clients. */
  MCP_EXTRA_REDIRECT_URIS?: string;
}
