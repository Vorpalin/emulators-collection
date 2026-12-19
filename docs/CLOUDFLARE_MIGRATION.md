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
| HTTP API and static app hosting | Cloudflare Workers |
| API framework | Hono |
| Authentication | Better Auth |
| Relational data | Cloudflare D1 |
| Battery RAM and save-state payloads | Cloudflare R2 |
| Transactional email | Resend Free |
| Frontend | React + TypeScript |

The frontend talks to a same-origin `/api` endpoint. Authentication cookies are HTTP-only and scoped to the PortalByte origin. The Worker validates the session on every account-owned operation and derives the owner ID from the session; clients never choose an owner ID.

## Free-tier policy

- Cloudflare Workers Free: respect the 100,000 requests/day and 10 ms CPU/invocation limits.
- D1 Free: respect 5 million rows read/day, 100,000 rows written/day and 5 GB total storage.
- R2: stay within the included storage and operation quotas; do not enable paid overages.
- Resend Free: maximum 3,000 transactional emails/month and 100/day.
- Configure usage alerts and avoid enabling paid plans, paid overages or automatic upgrades.
- Quotas can be changed by providers. Re-check provider pricing before deployment; free-tier availability is not a permanent guarantee.

## Authentication and email

Better Auth owns registration, email/password login, sessions, email verification and password reset. Resend is only the email delivery provider. The Resend API key and Better Auth secret are Worker secrets, never Vite variables or browser-visible configuration.

Email delivery failures must be surfaced safely without leaking whether an account exists. Password reset and verification tokens must be single-use and expire. Apply rate limits to registration, sign-in, verification and reset endpoints. Use secure, HTTP-only, same-site cookies and validate allowed origins.

## Data ownership and synchronization

- `users`, `sessions`, `accounts`, `verifications`: Better Auth-managed D1 tables.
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
- [ ] Cloud registration, verification, login, logout and password reset work end-to-end.
- [ ] Profiles and settings are persisted in D1.
- [ ] Game metadata, battery saves and save states synchronize across devices.
- [ ] ROM binaries never leave IndexedDB.
- [ ] API and object storage access are protected against cross-account access.
- [ ] Rate limiting, input validation, origin checks and secure cookie settings are tested.
- [ ] Local Worker/D1/R2 development and CI checks are documented and reproducible.
- [ ] Cloudflare and Resend setup requires only free plans and has no automatic paid overage.
- [ ] Frontend, Worker, browser smoke and existing C++ tests pass.
