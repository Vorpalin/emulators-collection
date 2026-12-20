import { proxyToApi, type PagesEnv } from "../_lib/proxy";

/**
 * Forward API requests through the Pages origin.
 *
 * Keeping the browser-facing URL on portalbyte.pages.dev makes Better Auth's
 * state cookie first-party. The Worker URL comes from the Pages environment.
 */
export async function onRequest({
  request,
  env,
}: {
  request: Request;
  env: PagesEnv;
}): Promise<Response> {
  return proxyToApi(request, env);
}
