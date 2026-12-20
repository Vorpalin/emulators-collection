import { env } from "cloudflare:workers";
import { beforeEach, describe, expect, it, vi } from "vitest";
import { createApp } from "../src/index";

const getSessionMock = vi.fn();
const authHandlerMock = vi.fn();

const app = createApp(() => ({
  api: { getSession: getSessionMock },
  handler: authHandlerMock,
}) as never);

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
    expect(await response.json()).toEqual({ status: "ok", service: "portalbyte-api" });
  });

  it("allows CORS requests from the configured frontend origin", async () => {
    const response = await fetchApi("/api/health", { headers: { Origin: env.APP_ORIGIN } });
    expect(response.headers.get("Access-Control-Allow-Origin")).toBe(env.APP_ORIGIN);
    expect(response.headers.get("Access-Control-Allow-Credentials")).toBe("true");
  });

  it("does not grant CORS access to an untrusted origin", async () => {
    const response = await fetchApi("/api/health", { headers: { Origin: "https://attacker.example" } });
    expect(response.headers.get("Access-Control-Allow-Origin")).not.toBe("https://attacker.example");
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
    expect(response.headers.get("Access-Control-Allow-Methods")).toContain("PUT");
    expect(response.headers.get("Access-Control-Allow-Headers")).toContain("Content-Type");
  });

  it("returns JSON 404 for unknown API routes", async () => {
    const response = await fetchApi("/api/does-not-exist");
    expect(response.status).toBe(404);
    expect(await response.json()).toEqual({ error: "Not found" });
  });

  it("routes MCP GET requests through the authenticated Streamable HTTP transport", async () => {
    // Use the real Better Auth instance here: requireMcpAuth needs its initialized auth context.
    const mcpApp = createApp();
    const response = await mcpApp.fetch(new Request(env.MCP_RESOURCE_URL), env);
    expect(response.status).toBe(401);
    expect(response.headers.get("WWW-Authenticate")).toContain("oauth-protected-resource");
  });

  it("publishes RFC 9728 protected-resource metadata on both standard paths", async () => {
    for (const path of [
      "/.well-known/oauth-protected-resource",
      "/.well-known/oauth-protected-resource/mcp",
    ]) {
      const response = await fetchApi(path);
      expect(response.status).toBe(200);
      expect(response.headers.get("Access-Control-Allow-Origin")).toBe("*");
      expect(await response.json()).toEqual({
        resource: env.MCP_RESOURCE_URL,
        authorization_servers: [new URL("/api/auth", env.BETTER_AUTH_URL).toString()],
        scopes_supported: [
          "openid",
          "profile",
          "email",
          "offline_access",
          "portalbyte:systems:read",
          "portalbyte:sessions:read",
          "portalbyte:sessions:control",
        ],
        bearer_methods_supported: ["header"],
      });
    }
  });

  it("forwards issuer-path OAuth discovery aliases to Better Auth", async () => {
    for (const [path, expectedPath] of [
      ["/.well-known/oauth-authorization-server/api/auth", "/api/auth/.well-known/oauth-authorization-server"],
      ["/.well-known/openid-configuration/api/auth", "/api/auth/.well-known/openid-configuration"],
    ]) {
      authHandlerMock.mockClear();
      const response = await fetchApi(path);
      expect(response.status).toBe(200);
      expect(response.headers.get("Access-Control-Allow-Origin")).toBe("*");
      expect(authHandlerMock).toHaveBeenCalledOnce();
      const forwardedRequest = authHandlerMock.mock.calls[0]?.[0] as Request;
      expect(new URL(forwardedRequest.url).pathname).toBe(expectedPath);
    }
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
      expect(await response.json()).toEqual({ error: "Internal server error" });
    } finally {
      errorSpy.mockRestore();
    }
  });
});
