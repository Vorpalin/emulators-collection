import { Hono } from "hono";
import { cors } from "hono/cors";
import { createAuth, MCP_OAUTH_SCOPES } from "./auth";
import { createAccount } from "./account";
import { createEmulatorRoutes } from "./emulator";
import type { Env } from "./env";
import { createMcpRoute } from "./mcp";
import { pruneUnusedDynamicClients } from "./oauth-clients";

type AuthFactory = typeof createAuth;

function withPublicMetadataCors(response: Response): Response {
  const headers = new Headers(response.headers);
  headers.set("Access-Control-Allow-Origin", "*");
  headers.set("Cache-Control", "public, max-age=300");
  headers.delete("Access-Control-Allow-Credentials");
  return new Response(response.body, {
    status: response.status,
    statusText: response.statusText,
    headers,
  });
}

function protectedResourceMetadata(env: Env): Response {
  const authorizationServer = new URL("/api/auth", env.BETTER_AUTH_URL).toString();
  return withPublicMetadataCors(Response.json({
    resource: env.MCP_RESOURCE_URL,
    authorization_servers: [authorizationServer],
    scopes_supported: [...MCP_OAUTH_SCOPES],
    bearer_methods_supported: ["header"],
  }));
}

export function createApp(authFactory: AuthFactory = createAuth) {
  const app = new Hono<{ Bindings: Env }>();
  const mcpRoute = createMcpRoute(authFactory);

  const corsMiddleware = cors({
    origin: (origin, context) =>
      origin === context.env.APP_ORIGIN ? origin : "",
    allowHeaders: ["Content-Type"],
    allowMethods: ["GET", "POST", "PUT", "PATCH", "DELETE", "OPTIONS"],
    credentials: true,
    maxAge: 600,
  });

  app.use("/api/*", async (context, next) => {
    const path = context.req.path;
    const isPublicAuthMetadata =
      path === "/api/auth/.well-known/oauth-authorization-server" ||
      path === "/api/auth/.well-known/openid-configuration";

    if (isPublicAuthMetadata) {
      await next();
      return withPublicMetadataCors(context.res);
    }

    // WebSocket upgrades have their own strict Origin check in the Durable Object.
    // Avoid wrapping a 101 response in the regular HTTP CORS middleware.
    if (context.req.header("Upgrade")?.toLowerCase() === "websocket") {
      return next();
    }
    return corsMiddleware(context, next);
  });

  app.onError((error, context) => {
    console.error("Unhandled API error", {
      name: error.name,
      message: error.message,
      stack: error.stack,
      cause: error.cause,
    });

    return context.json({ error: "Internal server error" }, 500);
  });

  app.get("/api/health", (context) =>
    context.json({ status: "ok", service: "portalbyte-api" }),
  );

  // RFC 9728 metadata belongs to the protected resource origin.
  app.get("/.well-known/oauth-protected-resource", (context) =>
    protectedResourceMetadata(context.env),
  );
  app.get("/.well-known/oauth-protected-resource/mcp", (context) =>
    protectedResourceMetadata(context.env),
  );

  // The issuer is https://portalbyte.pages.dev/api/auth. Expose RFC 8414/OIDC
  // path-inserted aliases and delegate their payload generation to Better Auth.
  app.get("/.well-known/oauth-authorization-server/api/auth", async (context) => {
    const target = new URL("/api/auth/.well-known/oauth-authorization-server", context.req.url);
    const response = await authFactory(context.env).handler(
      new Request(target, context.req.raw),
    );
    return withPublicMetadataCors(response);
  });
  app.get("/.well-known/openid-configuration/api/auth", async (context) => {
    const target = new URL("/api/auth/.well-known/openid-configuration", context.req.url);
    const response = await authFactory(context.env).handler(
      new Request(target, context.req.raw),
    );
    return withPublicMetadataCors(response);
  });

  app.all("/api/auth/*", (context) =>
    authFactory(context.env).handler(context.req.raw),
  );

  app.route("/api/account", createAccount(authFactory));
  app.route("/api/emulator", createEmulatorRoutes(authFactory));

  // Streamable HTTP uses POST for client messages and may use GET/DELETE for
  // server-initiated streams and session termination. Route all three methods
  // through the MCP transport so unsupported operations receive MCP/HTTP
  // responses instead of falling through to the Worker-wide JSON 404.
  app.on(["GET", "POST", "DELETE"], "/mcp", (context) =>
    mcpRoute(context.req.raw, context.env),
  );

  app.notFound((context) => context.json({ error: "Not found" }, 404));

  return app;
}

const app = createApp();

export default {
  fetch: (request: Request, env: Env, context: ExecutionContext) =>
    app.fetch(request, env, context),
  // Daily cron (see wrangler.jsonc): drop dynamic OAuth clients that were never used.
  scheduled: (_controller: ScheduledController, env: Env, context: ExecutionContext) => {
    context.waitUntil(pruneUnusedDynamicClients(env.DB));
  },
} satisfies ExportedHandler<Env>;

export { EmulatorSessionCoordinator } from "./emulator-session";
