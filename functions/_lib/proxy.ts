export interface PagesEnv {
  /** Origin of the Worker API, e.g. https://portalbyte-api.<subdomain>.workers.dev */
  API_ORIGIN?: string;
}

export async function proxyToApi(
  request: Request,
  env: PagesEnv,
  exposePublicMetadata = false,
): Promise<Response> {
  if (!env.API_ORIGIN) {
    return Response.json({ error: "API origin is not configured" }, { status: 500 });
  }

  const upstreamUrl = new URL(request.url);
  upstreamUrl.protocol = "https:";
  upstreamUrl.hostname = new URL(env.API_ORIGIN).hostname;
  upstreamUrl.port = "";

  const upstreamRequest = new Request(upstreamUrl, request);
  const response = await fetch(upstreamRequest, { redirect: "manual" });

  if (!exposePublicMetadata) return response;

  const headers = new Headers(response.headers);
  headers.set("Access-Control-Allow-Origin", "*");
  headers.set("Cache-Control", "public, max-age=300");
  headers.delete("Access-Control-Allow-Credentials");
  return new Response(response.body, {
    status: response.status,
    statusText: response.statusText,
    headers,
  });
}
