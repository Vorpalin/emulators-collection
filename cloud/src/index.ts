import { Hono } from "hono";
import { cors } from "hono/cors";
import { createAuth } from "./auth";
import { createAccount } from "./account";
import { createEmulatorRoutes } from "./emulator";
import type { Env } from "./env";
import { createMcpRoute } from "./mcp";

type AuthFactory = typeof createAuth;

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

  app.use("/api/*", (context, next) => {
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

  app.all("/api/auth/*", (context) =>
    authFactory(context.env).handler(context.req.raw),
  );

  app.route("/api/account", createAccount(authFactory));
  app.route("/api/emulator", createEmulatorRoutes(authFactory));

  app.post("/mcp", (context) =>
    mcpRoute(context.req.raw, context.env, context.executionCtx),
  );

  app.notFound((context) => context.json({ error: "Not found" }, 404));

  return app;
}

const app = createApp();
export default app;

export { EmulatorSessionCoordinator } from "./emulator-session";
