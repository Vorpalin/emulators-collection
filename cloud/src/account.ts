import { Hono } from "hono";
import { createMiddleware } from "hono/factory";
import type { Env } from "./env";
import { createAuth } from "./auth";

type Variables = { userId: string };
const account = new Hono<{ Bindings: Env; Variables: Variables }>();

const authenticated = createMiddleware<{ Bindings: Env; Variables: Variables }>(
  async (context, next) => {
    if (!["GET", "HEAD", "OPTIONS"].includes(context.req.method)) {
      const origin = context.req.header("Origin");
      if (origin && origin !== context.env.APP_ORIGIN) {
        return context.json({ error: "Origin not allowed" }, 403);
      }
    }

    const session = await createAuth(context.env).api.getSession({
      headers: context.req.raw.headers,
    });
    if (!session?.user) {
      return context.json({ error: "Authentication required" }, 401);
    }
    context.set("userId", session.user.id);
    await next();
  },
);

account.use("*", authenticated);

const SYSTEMS = new Set([
  "chip8",
  "atari2600",
  "gameboy",
  "nes",
  "mastersystem",
  "gamegear",
  "megadrive",
]);

async function ownsGame(db: D1Database, userId: string, gameId: string) {
  return db
    .prepare("SELECT id FROM games WHERE id = ? AND owner_id = ?")
    .bind(gameId, userId)
    .first<{ id: string }>();
}

account.get("/me", async (context) => {
  const userId = context.get("userId");
  const session = await createAuth(context.env).api.getSession({
    headers: context.req.raw.headers,
  });
  const user = session?.user;
  if (!user) return context.json({ error: "Authentication required" }, 401);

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
  const body = await context.req.json<{
    key_bindings?: unknown;
    crt_filter?: unknown;
    volume?: unknown;
  }>();
  if (
    (body.key_bindings !== undefined &&
      (typeof body.key_bindings !== "object" || body.key_bindings === null || Array.isArray(body.key_bindings))) ||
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

account.get("/games", async (context) => {
  const { results } = await context.env.DB.prepare(
    "SELECT id, title, system, size_bytes, created_at FROM games WHERE owner_id = ? ORDER BY created_at DESC",
  )
    .bind(context.get("userId"))
    .all();
  return context.json({ games: results });
});

account.post("/games", async (context) => {
  const body = await context.req.json<{
    id?: string;
    title?: string;
    system?: string;
    size_bytes?: number | null;
    created_at?: string;
  }>();

  if (
    !body.id ||
    !/^[0-9a-f-]{36}$/i.test(body.id) ||
    !body.title?.trim() ||
    body.title.length > 120 ||
    !body.system ||
    !SYSTEMS.has(body.system) ||
    (body.size_bytes !== undefined &&
      body.size_bytes !== null &&
      (!Number.isSafeInteger(body.size_bytes) || body.size_bytes < 0))
  ) {
    return context.json({ error: "Invalid game metadata" }, 400);
  }

  const userId = context.get("userId");
  await context.env.DB.prepare(
    "INSERT INTO games (id, owner_id, title, system, size_bytes) VALUES (?, ?, ?, ?, ?)",
  )
    .bind(body.id, userId, body.title.trim(), body.system, body.size_bytes ?? null)
    .run();

  return context.json(
    {
      id: body.id,
      title: body.title.trim(),
      system: body.system,
      size_bytes: body.size_bytes ?? null,
    },
    201,
  );
});

account.patch("/games/:gameId", async (context) => {
  const gameId = context.req.param("gameId");
  const body = await context.req.json<{ title?: string }>();
  if (!body.title?.trim() || body.title.length > 120) {
    return context.json({ error: "Invalid game title" }, 400);
  }

  const result = await context.env.DB.prepare(
    "UPDATE games SET title = ?, updated_at = datetime('now') WHERE id = ? AND owner_id = ?",
  )
    .bind(body.title.trim(), gameId, context.get("userId"))
    .run();
  if (!result.meta.changes) return context.json({ error: "Game not found" }, 404);
  return context.json({ id: gameId, title: body.title.trim() });
});

account.delete("/games/:gameId", async (context) => {
  const gameId = context.req.param("gameId");
  const userId = context.get("userId");
  const game = await ownsGame(context.env.DB, userId, gameId);
  if (!game) return context.json({ error: "Game not found" }, 404);

  const saves = await context.env.DB.prepare(
    "SELECT object_key FROM save_states WHERE game_id = ? AND owner_id = ? UNION SELECT object_key FROM battery_saves WHERE game_id = ? AND owner_id = ?",
  )
    .bind(gameId, userId, gameId, userId)
    .all<{ object_key: string }>();

  await Promise.all(saves.results.map(({ object_key }) => context.env.SAVES.delete(object_key)));
  await context.env.DB.prepare("DELETE FROM games WHERE id = ? AND owner_id = ?")
    .bind(gameId, userId)
    .run();
  return context.body(null, 204);
});

account.put("/games/:gameId/states/:slotId", async (context) => {
  const { gameId, slotId } = context.req.param();
  const userId = context.get("userId");
  if (!/^[a-zA-Z0-9_-]{1,80}$/.test(slotId)) {
    return context.json({ error: "Invalid save-state slot" }, 400);
  }
  if (!(await ownsGame(context.env.DB, userId, gameId))) {
    return context.json({ error: "Game not found" }, 404);
  }

  const body = await context.req.json<{ name?: string; data?: string }>();
  if (
    !body.name?.trim() ||
    body.name.length > 80 ||
    typeof body.data !== "string" ||
    body.data.length === 0
  ) {
    return context.json({ error: "Invalid save-state payload" }, 400);
  }
  if (new TextEncoder().encode(body.data).byteLength > 8 * 1024 * 1024) {
    return context.json({ error: "Save state exceeds the 8 MiB limit" }, 413);
  }
  try {
    const parsed = JSON.parse(body.data) as unknown;
    if (typeof parsed !== "object" || parsed === null || Array.isArray(parsed)) {
      return context.json({ error: "Save state must contain a JSON object" }, 400);
    }
  } catch {
    return context.json({ error: "Save state must contain valid JSON" }, 400);
  }

  const objectKey = `users/${userId}/games/${gameId}/states/${slotId}.json`;
  await context.env.SAVES.put(objectKey, body.data, {
    httpMetadata: { contentType: "application/json" },
  });
  await context.env.DB.prepare(
    `INSERT INTO save_states (game_id, slot_id, owner_id, name, object_key)
     VALUES (?, ?, ?, ?, ?)
     ON CONFLICT(game_id, slot_id) DO UPDATE SET
       name = excluded.name,
       object_key = excluded.object_key,
       updated_at = datetime('now')
     WHERE save_states.owner_id = excluded.owner_id`,
  )
    .bind(gameId, slotId, userId, body.name.trim(), objectKey)
    .run();

  return context.json({ gameId, slotId, name: body.name.trim() });
});

account.get("/games/:gameId/states", async (context) => {
  const { gameId } = context.req.param();
  const userId = context.get("userId");
  if (!(await ownsGame(context.env.DB, userId, gameId))) {
    return context.json({ error: "Game not found" }, 404);
  }

  const { results } = await context.env.DB.prepare(
    "SELECT slot_id, name, created_at, updated_at FROM save_states WHERE game_id = ? AND owner_id = ? ORDER BY updated_at DESC",
  )
    .bind(gameId, userId)
    .all();
  return context.json({ saveStates: results });
});

account.get("/games/:gameId/states/:slotId", async (context) => {
  const { gameId, slotId } = context.req.param();
  const userId = context.get("userId");
  const row = await context.env.DB.prepare(
    "SELECT object_key, name FROM save_states WHERE game_id = ? AND slot_id = ? AND owner_id = ?",
  )
    .bind(gameId, slotId, userId)
    .first<{ object_key: string; name: string }>();
  if (!row) return context.json({ error: "Save state not found" }, 404);

  const object = await context.env.SAVES.get(row.object_key);
  if (!object) return context.json({ error: "Save state not found" }, 404);
  return new Response(object.body, {
    headers: { "Content-Type": "application/json", "Cache-Control": "private, no-store" },
  });
});

account.delete("/games/:gameId/states/:slotId", async (context) => {
  const { gameId, slotId } = context.req.param();
  const userId = context.get("userId");
  const row = await context.env.DB.prepare(
    "SELECT object_key FROM save_states WHERE game_id = ? AND slot_id = ? AND owner_id = ?",
  )
    .bind(gameId, slotId, userId)
    .first<{ object_key: string }>();
  if (!row) return context.json({ error: "Save state not found" }, 404);

  await context.env.SAVES.delete(row.object_key);
  await context.env.DB.prepare(
    "DELETE FROM save_states WHERE game_id = ? AND slot_id = ? AND owner_id = ?",
  )
    .bind(gameId, slotId, userId)
    .run();
  return context.body(null, 204);
});

account.put("/games/:gameId/battery", async (context) => {
  const { gameId } = context.req.param();
  const userId = context.get("userId");
  if (!(await ownsGame(context.env.DB, userId, gameId))) {
    return context.json({ error: "Game not found" }, 404);
  }

  const data = await context.req.arrayBuffer();
  if (data.byteLength > 2 * 1024 * 1024) {
    return context.json({ error: "Battery save exceeds the 2 MiB limit" }, 413);
  }
  const objectKey = `users/${userId}/games/${gameId}/battery.sav`;
  await context.env.SAVES.put(objectKey, data, {
    httpMetadata: { contentType: "application/octet-stream" },
  });
  await context.env.DB.prepare(
    `INSERT INTO battery_saves (game_id, owner_id, object_key)
     VALUES (?, ?, ?)
     ON CONFLICT(game_id) DO UPDATE SET
       object_key = excluded.object_key,
       updated_at = datetime('now')
     WHERE battery_saves.owner_id = excluded.owner_id`,
  )
    .bind(gameId, userId, objectKey)
    .run();
  return context.body(null, 204);
});

account.get("/games/:gameId/battery", async (context) => {
  const { gameId } = context.req.param();
  const row = await context.env.DB.prepare(
    "SELECT object_key FROM battery_saves WHERE game_id = ? AND owner_id = ?",
  )
    .bind(gameId, context.get("userId"))
    .first<{ object_key: string }>();
  if (!row) return context.json({ error: "Battery save not found" }, 404);
  const object = await context.env.SAVES.get(row.object_key);
  if (!object) return context.json({ error: "Battery save not found" }, 404);
  return new Response(object.body, {
    headers: { "Content-Type": "application/octet-stream", "Cache-Control": "private, no-store" },
  });
});

export default account;
