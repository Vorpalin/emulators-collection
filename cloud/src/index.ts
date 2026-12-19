import { Hono } from "hono";
import { cors } from "hono/cors";
import { createAuth } from "./auth";
import account from "./account";
import type { Env } from "./env";

const app = new Hono<{ Bindings: Env }>();

app.use(
  "/api/*",
  cors({
    origin: (origin, context) =>
      origin === context.env.APP_ORIGIN ? origin : "",
    allowHeaders: ["Content-Type"],
    allowMethods: ["GET", "POST", "PUT", "PATCH", "DELETE", "OPTIONS"],
    credentials: true,
    maxAge: 600,
  }),
);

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
  createAuth(context.env).handler(context.req.raw),
);

app.route("/api/account", account);

app.notFound((context) =>
  context.json({ error: "Not found" }, 404),
);

app.onError((error, context) => {
  console.error("Unhandled API error", error);
  return context.json({ error: "Internal server error" }, 500);
});

export default app;
