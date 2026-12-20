# Cloudflare migration

This document is the implementation contract for replacing Supabase with a Cloudflare-native backend.

## Goals

- Keep Browser and Guest modes fully local and usable without an account or network.
- Make Google account authentication available in Cloud mode.
- Remove the Supabase SDK, project configuration, secrets, schema and runtime references.
- Keep ROM binaries, save states and battery saves in browser-local storage. PortalByte must not upload, proxy, distribute or host these files.
- Store only authentication data, profile metadata and account settings in D1 for this first version.
- Keep the default deployment within free-tier quotas. Never silently enable a paid plan or paid overage.

## Target architecture

| Concern | Service |
| --- | --- |
| HTTP API | Cloudflare Workers |
| API framework | Hono |
| Authentication | Better Auth with Google OAuth |
| Relational data | Cloudflare D1 |
| Frontend | React + TypeScript on Cloudflare Pages |

The frontend calls `/api/*` on its own Pages origin. A Pages Function proxies these requests to the Worker so Better Auth cookies are first-party rather than third-party. Authentication cookies are HTTP-only. The Worker validates the session on every account-owned operation and derives the owner ID from the session; clients never choose an owner ID.

## Free-tier policy

- Keep Workers and D1 on their free plans and respect published quotas.
- Do not provision R2 or enable paid overages.
- Quotas can be changed by providers. Re-check provider pricing before deployment; free-tier availability is not a permanent guarantee.

## Authentication

Better Auth owns Google OAuth sign-in and session management. The OAuth client uses only the standard OpenID Connect scopes `openid`, `email` and `profile`. The Google Client ID and Client Secret are Worker secrets/configuration values; the secret must be stored as an encrypted Worker secret, never in source control or browser-visible frontend configuration.

The OAuth consent screen remains in Testing mode until the app is ready for publication. Only explicitly configured test users can sign in while it remains in that mode. Use secure, HTTP-only cookies, validate allowed origins and apply rate limits to sign-in and callback endpoints.

## Data ownership and local data

- `user`, `session`, `account`, `verification`: Better Auth-managed D1 tables.
- `profiles`: username and profile metadata.
- `user_settings`: account settings and keyboard bindings.

ROMs, save states, battery saves and emulator runtime data remain local in the browser. They are not uploaded and are not synchronized between devices in this version.

## Migration assumptions

There are no existing production users or account-owned data to migrate. Create a clean D1 schema; do not build a Supabase export/import pipeline or dual-write compatibility layer.

## Pull request acceptance criteria

- [ ] No Supabase package, client, secrets, environment variables, policies, workflows or operational docs remain.
- [ ] Browser mode works without a backend.
- [ ] Guest mode works without an account and stores settings locally.
- [ ] Google sign-in, callback, session creation and logout work end-to-end through the same-origin Pages proxy.
- [ ] Profiles and account settings are persisted in D1.
- [ ] ROM binaries, save states and battery saves never leave browser-local storage.
- [ ] API access is protected against cross-account access.
- [ ] Rate limiting, input validation, origin checks and secure cookie settings are tested.
- [ ] Local Worker/D1 development and CI checks are documented and reproducible.
- [ ] Cloudflare resources remain on free plans with no automatic paid overage.
- [ ] Frontend, Worker, browser smoke and existing C++ tests pass.
