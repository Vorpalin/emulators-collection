# Cloudflare migration

This document is the implementation contract for replacing Supabase with a Cloudflare-native backend.

## Goals

- Keep Browser and Guest modes fully local and usable without an account or network.
- Make Cloud mode fully functional before this migration is merged.
- Remove the Supabase SDK, project configuration, secrets, schema and runtime references.
- Keep ROM binaries in the browser's IndexedDB. PortalByte must not upload, proxy, distribute or host ROM files.
- Synchronize account-owned metadata, settings, battery saves and save-state slots between a user's devices.
- Keep the default deployment within free-tier quotas. Never silently enable a paid plan or paid overage.

## Target architecture

| Concern | Service |
| --- | --- |
| HTTP API and static app hosting | Cloudflare Workers and Pages |
| API framework | Hono |
| Authentication | Better Auth with Google OAuth |
| Relational data | Cloudflare D1 |
| Battery RAM and save-state payloads | Cloudflare R2 |
| Frontend | React + TypeScript |

The frontend talks to the Worker API at a configured origin. Authentication cookies are HTTP-only and scoped to the PortalByte origin. The Worker validates the session on every account-owned operation and derives the owner ID from the session; clients never choose an owner ID.

## Free-tier policy

- Keep Workers and D1 on their free plans and respect published quotas.
- Use R2 within its included storage and operation quotas; do not enable paid overages.
- Do not configure automatic upgrades or paid overages.
- Quotas can be changed by providers. Re-check provider pricing before deployment; free-tier availability is not a permanent guarantee.

## Authentication

Better Auth owns Google OAuth sign-in and session management. The OAuth client uses only the standard OpenID Connect scopes `openid`, `email` and `profile`. The Google Client ID and Client Secret are Worker configuration values; the secret must be stored as an encrypted Worker secret, never in source control or browser-visible frontend configuration.

The OAuth consent screen remains in Testing mode until the app is ready for publication. Only explicitly configured test users can sign in while it remains in that mode. Use secure, HTTP-only cookies, validate allowed origins and apply rate limits to sign-in and callback endpoints.

## Data ownership and synchronization

- `user`, `session`, `account`, `verification`: Better Auth-managed D1 tables.
- `profiles`: username and profile metadata.
- `user_settings`: account settings and keyboard bindings.
- `games`: cloud library metadata only (never ROM bytes).
- `save_states`: owner/game/slot metadata and R2 object key.
- `battery_saves`: owner/game metadata and R2 object key.

ROMs remain local. A game can therefore appear in a cloud-synced library on another device while still requiring the user to import the ROM on that device. Save-state and battery-save synchronization is available only when the corresponding ROM is present locally.

All database queries must be scoped by the authenticated user ID. R2 object keys must include the authenticated user ID, and every read/write/delete must first verify ownership in D1. Never accept arbitrary R2 keys from the client.

## Migration assumptions

There are no existing production users or account-owned data to migrate. Create a clean D1 schema; do not build a Supabase export/import pipeline or dual-write compatibility layer.

## Pull request acceptance criteria

- [ ] No Supabase package, client, secrets, environment variables, policies, workflows or operational docs remain.
- [ ] Browser mode works without a backend.
- [ ] Guest mode works without an account and stores settings locally.
- [ ] Google sign-in, callback, session creation and logout work end-to-end.
- [ ] Profiles and settings are persisted in D1.
- [ ] Game metadata, battery saves and save states synchronize across devices.
- [ ] ROM binaries never leave IndexedDB.
- [ ] API and object storage access are protected against cross-account access.
- [ ] Rate limiting, input validation, origin checks and secure cookie settings are tested.
- [ ] Local Worker/D1/R2 development and CI checks are documented and reproducible.
- [ ] Cloudflare resources remain on free plans with no automatic paid overage.
- [ ] Frontend, Worker, browser smoke and existing C++ tests pass.
