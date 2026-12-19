const API_ORIGIN = "https://portalbyte-api.alexis-mialon69.workers.dev";

/**
 * Forward API requests through the Pages origin.
 *
 * Keeping the browser-facing URL on portalbyte.pages.dev makes Better Auth's
 * state cookie first-party. Direct browser requests to the workers.dev host
 * are cross-site and may be blocked by third-party-cookie protections.
 */
export async function onRequest({ request }: { request: Request }): Promise<Response> {
  const upstreamUrl = new URL(request.url);
  upstreamUrl.protocol = "https:";
  upstreamUrl.hostname = new URL(API_ORIGIN).hostname;
  upstreamUrl.port = "";

  const upstreamRequest = new Request(upstreamUrl, request);
  return fetch(upstreamRequest, { redirect: "manual" });
}
