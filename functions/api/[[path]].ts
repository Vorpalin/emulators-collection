interface PagesEnv {
  /** Origin of the Worker API, e.g. https://portalbyte-api.<subdomain>.workers.dev */
  API_ORIGIN?: string;
}

/**
 * Forward API requests through the Pages origin.
 *
 * Keeping the browser-facing URL on portalbyte.pages.dev makes Better Auth's
 * state cookie first-party. Direct browser requests to the workers.dev host
 * are cross-site and may be blocked by third-party-cookie protections.
 *
 * The Worker origin is read from the `API_ORIGIN` Pages environment variable so
 * that no account-specific hostname is committed to the repository.
 */
export async function onRequest({
  request,
  env,
}: {
  request: Request;
  env: PagesEnv;
}): Promise<Response> {
  if (!env.API_ORIGIN) {
    return Response.json({ error: "API origin is not configured" }, { status: 500 });
  }

  const upstreamUrl = new URL(request.url);
  upstreamUrl.protocol = "https:";
  upstreamUrl.hostname = new URL(env.API_ORIGIN).hostname;
  upstreamUrl.port = "";

  const upstreamRequest = new Request(upstreamUrl, request);
  return fetch(upstreamRequest, { redirect: "manual" });
}
