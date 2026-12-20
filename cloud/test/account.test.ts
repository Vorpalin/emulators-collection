import { env } from "cloudflare:workers";
import { beforeEach, describe, expect, it, vi } from "vitest";

const { getSessionMock } = vi.hoisted(() => ({
  getSessionMock: vi.fn(),
}));

vi.mock("../src/auth", () => ({
  createAuth: () => ({
    api: { getSession: getSessionMock },
    handler: vi.fn(),
  }),
}));

import app from "../src/index";

function fetchAccount(
  path: string,
  options: {
    method?: string;
    userId?: string;
    origin?: string | null;
    body?: string;
    contentType?: string;
  } = {},
) {
  const headers = new Headers();
  if (options.origin !== null) {
    headers.set("Origin", options.origin ?? env.APP_ORIGIN);
  }
  if (options.contentType !== undefined) {
    headers.set("Content-Type", options.contentType);
  }
  if (options.userId) {
    headers.set("x-test-user-id", options.userId);
  }

  return app.fetch(
    new Request(new URL(path, env.APP_ORIGIN), {
      method: options.method ?? "GET",
      headers,
      body: options.body,
    }),
    env,
  );
}

async function seedUser(id: string) {
  await env.DB.prepare(
    "INSERT INTO user (id, name, email, emailVerified, createdAt, updatedAt) VALUES (?, ?, ?, 1, ?, ?)",
  )
    .bind(id, id, `${id}@example.test`, Date.now(), Date.now())
    .run();
}

describe("Account API", () => {
  beforeEach(async () => {
    vi.clearAllMocks();
    getSessionMock.mockImplementation(
      async ({ headers }: { headers: Headers }) => {
        const userId = headers.get("x-test-user-id");
        return userId
          ? {
              user: {
                id: userId,
                email: `${userId}@example.test`,
                name: userId,
              },
            }
          : null;
      },
    );

    await env.DB.prepare("DELETE FROM user").run();
  });

  it("rejects account access without an authenticated session", async () => {
    const response = await fetchAccount("/api/account/me");

    expect(response.status).toBe(401);
    expect(await response.json()).toEqual({
      error: "Authentication required",
    });
  });

  it("creates and returns the authenticated user's profile", async () => {
    await seedUser("user-a");

    const response = await fetchAccount("/api/account/me", {
      userId: "user-a",
    });
    const body = await response.json<{
      user: { id: string; email: string };
      profile: { username: string };
    }>();

    expect(response.status).toBe(200);
    expect(body.user).toEqual({
      id: "user-a",
      email: "user-a@example.test",
    });
    expect(body.profile.username).toBe("user-a");
  });

  it("returns an existing profile without creating a duplicate", async () => {
    await seedUser("user-a");
    await env.DB.prepare(
      "INSERT INTO profiles (user_id, username) VALUES (?, ?)",
    )
      .bind("user-a", "custom-name")
      .run();

    const response = await fetchAccount("/api/account/me", {
      userId: "user-a",
    });
    const body = await response.json<{ profile: { username: string } }>();

    expect(response.status).toBe(200);
    expect(body.profile.username).toBe("custom-name");
  });

  it("returns default settings for a new account", async () => {
    await seedUser("user-a");

    const response = await fetchAccount("/api/account/settings", {
      userId: "user-a",
    });

    expect(response.status).toBe(200);
    expect(await response.json()).toEqual({
      key_bindings: {},
      crt_filter: true,
      volume: 80,
    });
  });

  it("creates settings and merges subsequent partial updates", async () => {
    await seedUser("user-a");

    const first = await fetchAccount("/api/account/settings", {
      method: "PUT",
      userId: "user-a",
      contentType: "application/json",
      body: JSON.stringify({
        key_bindings: { a: "KeyA" },
        volume: 42,
      }),
    });

    expect(first.status).toBe(200);
    expect(await first.json()).toEqual({
      key_bindings: { a: "KeyA" },
      crt_filter: true,
      volume: 42,
    });

    const second = await fetchAccount("/api/account/settings", {
      method: "PUT",
      userId: "user-a",
      contentType: "application/json",
      body: JSON.stringify({ crt_filter: false }),
    });

    expect(second.status).toBe(200);
    expect(await second.json()).toEqual({
      key_bindings: { a: "KeyA" },
      crt_filter: false,
      volume: 42,
    });
  });

  it("rejects state-changing requests without the exact frontend origin", async () => {
    await seedUser("user-a");

    const missingOrigin = await fetchAccount("/api/account/settings", {
      method: "PUT",
      userId: "user-a",
      origin: null,
      contentType: "application/json",
      body: JSON.stringify({ volume: 20 }),
    });
    const foreignOrigin = await fetchAccount("/api/account/settings", {
      method: "PUT",
      userId: "user-a",
      origin: "https://attacker.example",
      contentType: "application/json",
      body: JSON.stringify({ volume: 20 }),
    });

    expect(missingOrigin.status).toBe(403);
    expect(foreignOrigin.status).toBe(403);
  });

  it("rejects malformed JSON", async () => {
    await seedUser("user-a");

    const response = await fetchAccount("/api/account/settings", {
      method: "PUT",
      userId: "user-a",
      contentType: "application/json",
      body: "{",
    });

    expect(response.status).toBe(400);
    expect(await response.json()).toEqual({ error: "Invalid JSON body" });
  });

  it.each([
    ["null payload", "null"],
    ["array payload", "[]"],
    ["volume below zero", JSON.stringify({ volume: -1 })],
    ["volume above one hundred", JSON.stringify({ volume: 101 })],
    ["fractional volume", JSON.stringify({ volume: 12.5 })],
    ["non-boolean CRT filter", JSON.stringify({ crt_filter: 1 })],
    ["array key bindings", JSON.stringify({ key_bindings: [] })],
    ["null key bindings", JSON.stringify({ key_bindings: null })],
    [
      "oversized key bindings",
      JSON.stringify({ key_bindings: { mapping: "x".repeat(8_200) } }),
    ],
  ])("rejects invalid settings: %s", async (_label, body) => {
    await seedUser("user-a");

    const response = await fetchAccount("/api/account/settings", {
      method: "PUT",
      userId: "user-a",
      contentType: "application/json",
      body,
    });

    expect(response.status).toBe(400);
    expect(await response.json()).toEqual({
      error: "Invalid settings payload",
    });
  });

  it("isolates settings between different authenticated users", async () => {
    await seedUser("user-a");
    await seedUser("user-b");

    await fetchAccount("/api/account/settings", {
      method: "PUT",
      userId: "user-a",
      contentType: "application/json",
      body: JSON.stringify({ volume: 10 }),
    });

    const response = await fetchAccount("/api/account/settings", {
      userId: "user-b",
    });

    expect(response.status).toBe(200);
    expect(await response.json()).toEqual({
      key_bindings: {},
      crt_filter: true,
      volume: 80,
    });
  });
});
