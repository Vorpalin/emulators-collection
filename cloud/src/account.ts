import { Hono } from "hono";
import { createMiddleware } from "hono/factory";
import type { Env } from "./env";
import { createAuth } from "./auth";

const MAX_KEY_BINDINGS_BYTES = 8 * 1024;

type SessionUser = { id: string; email: string; name?: string | null };
type Variables = { userId: string; user: SessionUser };
type AuthFactory = typeof createAuth;

export function createAccount(authFactory: AuthFactory = createAuth) {
  const account = new Hono<{ Bindings: Env; Variables: Variables }>();

  const authenticated = createMiddleware<{ Bindings: Env; Variables: Variables }>(
    async (context, next) => {
      if (!["GET", "HEAD", "OPTIONS"].includes(context.req.method)) {
        const origin = context.req.header("Origin");
        if (origin !== context.env.APP_ORIGIN) {
          return context.json({ error: "Origin not allowed" }, 403);
        }
      }

      const session = await authFactory(context.env).api.getSession({
        headers: context.req.raw.headers,
      });
      if (!session?.user) {
        return context.json({ error: "Authentication required" }, 401);
      }
      context.set("userId", session.user.id);
      context.set("user", session.user);
      await next();
    },
  );

  account.use("*", authenticated);

  account.get("/me", async (context) => {
    const userId = context.get("userId");
    const user = context.get("user");

    await context.env.DB.prepare(
      "INSERT OR IGNORE INTO profiles (user_id, username) VALUES (?, ?)",
    )
      .bind(userId, user.name || `user_${userId.slice(0, 8)}`)
      .run();

    const profile = await context.env.DB.prepare(
      "SELECT username, created_at, updated_at FROM profiles WHERE user_id = ?",
    )
      .bind(userId)
      .first();
    return context.json({ user: { id: user.id, email: user.email }, profile });
  });

  account.get("/settings", async (context) => {
    const row = await context.env.DB.prepare(
      "SELECT key_bindings, crt_filter, volume, updated_at FROM user_settings WHERE user_id = ?",
    )
      .bind(context.get("userId"))
      .first<{ key_bindings: string; crt_filter: number; volume: number; updated_at: string }>();

    return context.json(
      row
        ? {
            key_bindings: JSON.parse(row.key_bindings),
            crt_filter: Boolean(row.crt_filter),
            volume: row.volume,
            updated_at: row.updated_at,
          }
        : { key_bindings: {}, crt_filter: true, volume: 80 },
    );
  });

  account.put("/settings", async (context) => {
    let body: {
      key_bindings?: unknown;
      crt_filter?: unknown;
      volume?: unknown;
    };
    try {
      body = await context.req.json();
    } catch {
      return context.json({ error: "Invalid JSON body" }, 400);
    }
    if (typeof body !== "object" || body === null || Array.isArray(body)) {
      return context.json({ error: "Invalid settings payload" }, 400);
    }

    if (
      (body.key_bindings !== undefined &&
        (typeof body.key_bindings !== "object" ||
          body.key_bindings === null ||
          Array.isArray(body.key_bindings) ||
          JSON.stringify(body.key_bindings).length > MAX_KEY_BINDINGS_BYTES)) ||
      (body.crt_filter !== undefined && typeof body.crt_filter !== "boolean") ||
      (body.volume !== undefined &&
        (!Number.isInteger(body.volume) || (body.volume as number) < 0 || (body.volume as number) > 100))
    ) {
      return context.json({ error: "Invalid settings payload" }, 400);
    }

    const userId = context.get("userId");
    const current = await context.env.DB.prepare(
      "SELECT key_bindings, crt_filter, volume FROM user_settings WHERE user_id = ?",
    )
      .bind(userId)
      .first<{ key_bindings: string; crt_filter: number; volume: number }>();

    const merged = {
      key_bindings: body.key_bindings ?? (current ? JSON.parse(current.key_bindings) : {}),
      crt_filter: body.crt_filter ?? (current ? Boolean(current.crt_filter) : true),
      volume: body.volume ?? current?.volume ?? 80,
    };

    await context.env.DB.prepare(
      `INSERT INTO user_settings (user_id, key_bindings, crt_filter, volume, updated_at)
       VALUES (?, ?, ?, ?, datetime('now'))
       ON CONFLICT(user_id) DO UPDATE SET
         key_bindings = excluded.key_bindings,
         crt_filter = excluded.crt_filter,
         volume = excluded.volume,
         updated_at = datetime('now')`,
    )
      .bind(userId, JSON.stringify(merged.key_bindings), Number(merged.crt_filter), merged.volume)
      .run();

    return context.json(merged);
  });

  return account;
}

export default createAccount();
