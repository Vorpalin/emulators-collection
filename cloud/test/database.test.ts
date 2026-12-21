import { env } from "cloudflare:workers";
import { beforeEach, describe, expect, it } from "vitest";

describe("D1 schema and migrations", () => {
  beforeEach(async () => {
    await env.DB.prepare("DELETE FROM user").run();
  });

  it("applies Better Auth and application migrations", async () => {
    const result = await env.DB.prepare(
      "SELECT name FROM sqlite_master WHERE type = 'table'",
    ).all<{ name: string }>();
    const tables = result.results.map((row) => row.name);

    expect(tables).toEqual(
      expect.arrayContaining([
        "user",
        "session",
        "account",
        "verification",
        "rateLimit",
        "jwks",
        "oauthClient",
        "oauthResource",
        "oauthClientResource",
        "oauthRefreshToken",
        "oauthAccessToken",
        "oauthConsent",
        "oauthClientAssertion",
        "profiles",
        "user_settings",
      ]),
    );
  });

  it("uses Better Auth native OAuth table and column names", async () => {
    const refreshTokenColumns = await env.DB.prepare(
      "PRAGMA table_info(oauthRefreshToken)",
    ).all<{ name: string }>();
    const columnNames = refreshTokenColumns.results.map((column) => column.name);

    expect(columnNames).toContain("rotatedAt");
    expect(columnNames).not.toContain("rotated_at");
  });

  it("enforces case-insensitive profile username uniqueness", async () => {
    const now = Date.now();
    await env.DB.prepare(
      "INSERT INTO user (id, name, email, emailVerified, createdAt, updatedAt) VALUES (?, ?, ?, 1, ?, ?), (?, ?, ?, 1, ?, ?)",
    )
      .bind(
        "user-a",
        "A",
        "a@example.test",
        now,
        now,
        "user-b",
        "B",
        "b@example.test",
        now,
        now,
      )
      .run();

    await env.DB.prepare(
      "INSERT INTO profiles (user_id, username) VALUES (?, ?)",
    )
      .bind("user-a", "PortalByte")
      .run();

    await expect(
      env.DB.prepare(
        "INSERT INTO profiles (user_id, username) VALUES (?, ?)",
      )
        .bind("user-b", "portalbyte")
        .run(),
    ).rejects.toThrow();
  });

  it("enforces database constraints on settings", async () => {
    const now = Date.now();
    await env.DB.prepare(
      "INSERT INTO user (id, name, email, emailVerified, createdAt, updatedAt) VALUES (?, ?, ?, 1, ?, ?)",
    )
      .bind("user-a", "A", "a@example.test", now, now)
      .run();

    await expect(
      env.DB.prepare(
        "INSERT INTO user_settings (user_id, volume) VALUES (?, ?)",
      )
        .bind("user-a", 101)
        .run(),
    ).rejects.toThrow();

    await expect(
      env.DB.prepare(
        "INSERT INTO user_settings (user_id, crt_filter) VALUES (?, ?)",
      )
        .bind("user-a", 2)
        .run(),
    ).rejects.toThrow();
  });

  it("cascades profile and settings deletion when a user is deleted", async () => {
    const now = Date.now();
    await env.DB.prepare(
      "INSERT INTO user (id, name, email, emailVerified, createdAt, updatedAt) VALUES (?, ?, ?, 1, ?, ?)",
    )
      .bind("user-a", "A", "a@example.test", now, now)
      .run();
    await env.DB.prepare(
      "INSERT INTO profiles (user_id, username) VALUES (?, ?)",
    )
      .bind("user-a", "user-a")
      .run();
    await env.DB.prepare(
      "INSERT INTO user_settings (user_id, volume) VALUES (?, ?)",
    )
      .bind("user-a", 40)
      .run();

    await env.DB.prepare("DELETE FROM user WHERE id = ?")
      .bind("user-a")
      .run();

    const profile = await env.DB.prepare(
      "SELECT user_id FROM profiles WHERE user_id = ?",
    )
      .bind("user-a")
      .first();
    const settings = await env.DB.prepare(
      "SELECT user_id FROM user_settings WHERE user_id = ?",
    )
      .bind("user-a")
      .first();

    expect(profile).toBeNull();
    expect(settings).toBeNull();
  });
});
