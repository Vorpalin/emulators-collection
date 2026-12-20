-- Better Auth OAuth Provider and JWT plugin tables.
-- Generated from cloud/auth.schema.ts. Existing user/session/account/verification
-- and rateLimit tables are already created by 0000_better_auth.sql.
-- Timestamps use Unix milliseconds, as expected by Better Auth.

CREATE TABLE IF NOT EXISTS jwks (
  id TEXT PRIMARY KEY NOT NULL,
  public_key TEXT NOT NULL,
  private_key TEXT NOT NULL,
  created_at INTEGER NOT NULL,
  expires_at INTEGER,
  alg TEXT,
  crv TEXT
);

CREATE TABLE IF NOT EXISTS oauth_client (
  id TEXT PRIMARY KEY NOT NULL,
  client_id TEXT NOT NULL UNIQUE,
  client_secret TEXT,
  client_discovery_id TEXT,
  disabled INTEGER DEFAULT 0,
  skip_consent INTEGER,
  enable_end_session INTEGER,
  subject_type TEXT,
  scopes TEXT,
  client_credentials_scopes TEXT DEFAULT '[]',
  user_id TEXT,
  created_at INTEGER,
  updated_at INTEGER,
  name TEXT,
  uri TEXT,
  icon TEXT,
  contacts TEXT,
  tos TEXT,
  policy TEXT,
  software_id TEXT,
  software_version TEXT,
  software_statement TEXT,
  redirect_uris TEXT NOT NULL,
  post_logout_redirect_uris TEXT,
  backchannel_logout_uri TEXT,
  backchannel_logout_session_required INTEGER,
  token_endpoint_auth_method TEXT,
  application_type TEXT,
  jwks TEXT,
  jwks_uri TEXT,
  grant_types TEXT,
  response_types TEXT,
  require_pkce INTEGER,
  dpop_bound_access_tokens INTEGER DEFAULT 0,
  reference_id TEXT,
  metadata TEXT,
  FOREIGN KEY (user_id) REFERENCES user(id) ON DELETE CASCADE
);

CREATE INDEX IF NOT EXISTS oauthClient_userId_idx ON oauth_client (user_id);

CREATE TABLE IF NOT EXISTS oauth_resource (
  id TEXT PRIMARY KEY NOT NULL,
  identifier TEXT NOT NULL UNIQUE,
  name TEXT NOT NULL,
  access_token_ttl INTEGER,
  refresh_token_ttl INTEGER,
  signing_algorithm TEXT,
  signing_key_id TEXT,
  allowed_scopes TEXT,
  custom_claims TEXT,
  dpop_bound_access_tokens_required INTEGER DEFAULT 0,
  disabled INTEGER DEFAULT 0,
  created_at INTEGER,
  updated_at INTEGER,
  policy_version INTEGER DEFAULT 1,
  metadata TEXT
);

CREATE TABLE IF NOT EXISTS oauth_client_resource (
  id TEXT PRIMARY KEY NOT NULL,
  client_id TEXT NOT NULL,
  resource_id TEXT NOT NULL,
  metadata TEXT,
  created_at INTEGER,
  FOREIGN KEY (client_id) REFERENCES oauth_client(client_id) ON DELETE CASCADE,
  FOREIGN KEY (resource_id) REFERENCES oauth_resource(identifier) ON DELETE CASCADE
);

CREATE UNIQUE INDEX IF NOT EXISTS oauthClientResource_clientId_resourceId_uidx
  ON oauth_client_resource (client_id, resource_id);
CREATE INDEX IF NOT EXISTS oauthClientResource_clientId_idx
  ON oauth_client_resource (client_id);
CREATE INDEX IF NOT EXISTS oauthClientResource_resourceId_idx
  ON oauth_client_resource (resource_id);

CREATE TABLE IF NOT EXISTS oauth_refresh_token (
  id TEXT PRIMARY KEY NOT NULL,
  token TEXT NOT NULL UNIQUE,
  client_id TEXT NOT NULL,
  session_id TEXT,
  user_id TEXT NOT NULL,
  reference_id TEXT,
  authorization_code_id TEXT,
  resources TEXT,
  requested_user_info_claims TEXT,
  expires_at INTEGER NOT NULL,
  created_at INTEGER NOT NULL,
  revoked INTEGER,
  rotated_at INTEGER,
  rotation_replay_response TEXT,
  rotation_replay_expires_at INTEGER,
  auth_time INTEGER,
  confirmation TEXT,
  scopes TEXT NOT NULL,
  FOREIGN KEY (client_id) REFERENCES oauth_client(client_id) ON DELETE CASCADE,
  FOREIGN KEY (session_id) REFERENCES session(id) ON DELETE SET NULL,
  FOREIGN KEY (user_id) REFERENCES user(id) ON DELETE CASCADE
);

CREATE INDEX IF NOT EXISTS oauthRefreshToken_clientId_idx
  ON oauth_refresh_token (client_id);
CREATE INDEX IF NOT EXISTS oauthRefreshToken_sessionId_idx
  ON oauth_refresh_token (session_id);
CREATE INDEX IF NOT EXISTS oauthRefreshToken_userId_idx
  ON oauth_refresh_token (user_id);
CREATE INDEX IF NOT EXISTS oauthRefreshToken_authorizationCodeId_idx
  ON oauth_refresh_token (authorization_code_id);

CREATE TABLE IF NOT EXISTS oauth_access_token (
  id TEXT PRIMARY KEY NOT NULL,
  token TEXT NOT NULL UNIQUE,
  client_id TEXT NOT NULL,
  session_id TEXT,
  user_id TEXT,
  reference_id TEXT,
  authorization_code_id TEXT,
  resources TEXT,
  requested_user_info_claims TEXT,
  refresh_id TEXT,
  expires_at INTEGER NOT NULL,
  created_at INTEGER NOT NULL,
  revoked INTEGER,
  confirmation TEXT,
  scopes TEXT NOT NULL,
  FOREIGN KEY (client_id) REFERENCES oauth_client(client_id) ON DELETE CASCADE,
  FOREIGN KEY (session_id) REFERENCES session(id) ON DELETE SET NULL,
  FOREIGN KEY (user_id) REFERENCES user(id) ON DELETE CASCADE,
  FOREIGN KEY (refresh_id) REFERENCES oauth_refresh_token(id) ON DELETE CASCADE
);

CREATE INDEX IF NOT EXISTS oauthAccessToken_clientId_idx
  ON oauth_access_token (client_id);
CREATE INDEX IF NOT EXISTS oauthAccessToken_sessionId_idx
  ON oauth_access_token (session_id);
CREATE INDEX IF NOT EXISTS oauthAccessToken_userId_idx
  ON oauth_access_token (user_id);
CREATE INDEX IF NOT EXISTS oauthAccessToken_authorizationCodeId_idx
  ON oauth_access_token (authorization_code_id);
CREATE INDEX IF NOT EXISTS oauthAccessToken_refreshId_idx
  ON oauth_access_token (refresh_id);

CREATE TABLE IF NOT EXISTS oauth_consent (
  id TEXT PRIMARY KEY NOT NULL,
  client_id TEXT NOT NULL,
  user_id TEXT,
  reference_id TEXT,
  resources TEXT,
  requested_user_info_claims TEXT,
  scopes TEXT NOT NULL,
  created_at INTEGER NOT NULL,
  updated_at INTEGER NOT NULL,
  FOREIGN KEY (client_id) REFERENCES oauth_client(client_id) ON DELETE CASCADE,
  FOREIGN KEY (user_id) REFERENCES user(id) ON DELETE CASCADE
);

CREATE INDEX IF NOT EXISTS oauthConsent_clientId_idx ON oauth_consent (client_id);
CREATE INDEX IF NOT EXISTS oauthConsent_userId_idx ON oauth_consent (user_id);

CREATE TABLE IF NOT EXISTS oauth_client_assertion (
  id TEXT PRIMARY KEY NOT NULL,
  expires_at INTEGER NOT NULL
);
