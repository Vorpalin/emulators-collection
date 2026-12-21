import { proxyToApi, type PagesEnv } from "../../../_lib/proxy";

/** OpenID Connect discovery alias for the /api/auth issuer path. */
export async function onRequest({
  request,
  env,
}: {
  request: Request;
  env: PagesEnv;
}): Promise<Response> {
  return proxyToApi(request, env, true);
}
