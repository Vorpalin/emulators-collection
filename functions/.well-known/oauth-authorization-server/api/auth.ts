import { proxyToApi, type PagesEnv } from "../../../_lib/proxy";

/** RFC 8414 path-inserted authorization-server metadata alias. */
export async function onRequest({
  request,
  env,
}: {
  request: Request;
  env: PagesEnv;
}): Promise<Response> {
  return proxyToApi(request, env, true);
}
