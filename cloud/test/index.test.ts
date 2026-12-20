import { env } from "cloudflare:workers";
import { beforeEach, describe, expect, it, vi } from "vitest";

const { getSessionMock, authHandlerMock } = vi.hoisted(() => ({
  getSessionMock: vi.fn(),
  authHandlerMock: vi.fn(),
}));

vi.mock("../src/auth", () => ({
  createAuth: () => ({
    api: { getSession: getSessionMock },
    handler: authHandlerMock,
  }),
}));

import app from "../src/index";

function fetchApi(path: string, init: RequestInit = {}) {
  const headers = new Headers(init.headers);
  return app.fetch(
    new Request(new URL(path, env.APP_ORIGIN), { ...init, headers }),
    env,
  );
}

describe("Worker HTTP surface", () => {
  beforeEach(() => {
    vi.clearAllMocks();
    authHandlerMock.mockResolvedValue(
      Response.json({ auth: "handled" }, { status: 200 }),
    );
  });

  it("returns a healthy service response", async () => {
    const response = await fetchApi("/api/health");

    expect(response.status).toBe(200);
    expect(await response.json()).toEqual({
      status: "ok",
      service: "portalbyte-api",
    });
  });

  it("allows CORS requests from the configured frontend origin", async () => {
    const response = await fetchApi("/api/health", {
      headers: { Origin: env.APP_ORIGIN },
    });

    expect(response.headers.get("Access-Control-Allow-Origin")).toBe(
      env.APP_ORIGIN,
    );
    expect(response.headers.get("Access-Control-Allow-Credentials")).toBe(
      "true",
    );
  });

  it("does not grant CORS access to an untrusted origin", async () => {
    const response = await fetchApi("/api/health", {
      headers: { Origin: "https://attacker.example" },
    });

    expect(response.headers.get("Access-Control-Allow-Origin")).not.toBe(
      "https://attacker.example",
    );
  });

  it("answers preflight requests with the configured methods and headers", async () => {
    const response = await fetchApi("/api/account/settings", {
      method: "OPTIONS",
      headers: {
        Origin: env.APP_ORIGIN,
        "Access-Control-Request-Method": "PUT",
        "Access-Control-Request-Headers": "content-type",
      },
    });

    expect(response.status).toBe(204);
    expect(response.headers.get("Access-Control-Allow-Methods")).toContain(
      "PUT",
    );
    expect(response.headers.get("Access-Control-Allow-Headers")).toContain(
      "Content-Type",
    );
  });

  it("returns JSON 404 for unknown API routes", async () => {
    const response = await fetchApi("/api/does-not-exist");

    expect(response.status).toBe(404);
    expect(await response.json()).toEqual({ error: "Not found" });
  });

  it("forwards Better Auth requests to its handler", async () => {
    const response = await fetchApi("/api/auth/get-session");

    expect(response.status).toBe(200);
    expect(await response.json()).toEqual({ auth: "handled" });
    expect(authHandlerMock).toHaveBeenCalledOnce();
  });

  it("converts unexpected handler errors to a generic JSON 500", async () => {
    authHandlerMock.mockRejectedValueOnce(new Error("sensitive internal detail"));
    const errorSpy = vi.spyOn(console, "error").mockImplementation(() => {});

    try {
      const response = await fetchApi("/api/auth/failing-route");

      expect(response.status).toBe(500);
      expect(await response.json()).toEqual({
        error: "Internal server error",
      });
      expect(await response.text().catch(() => "")).not.toContain(
        "sensitive internal detail",
      );
    } finally {
      errorSpy.mockRestore();
    }
  });
});
