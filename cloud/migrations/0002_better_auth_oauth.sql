-- Better Auth OAuth Provider and JWT plugin tables.
-- Column names follow the camelCase convention used by 0000_better_auth.sql.
-- Table names follow Better Auth's generated schema. Existing user/session/account/verification
-- and rateLimit tables are already created by 0000_better_auth.sql.
-- Timestamps use Unix milliseconds, as expected by Better Auth.

CREATE TABLE IF NOT EXISTS jwks (
  id TEXT PRIMARY KEY NOT NULL,
  publicKey TEXT NOT NULL,
  privateKey TEXT NOT NULL,
  createdAt INTEGER NOT NULL,
  expiresAt INTEGER,
  alg TEXT,
  crv TEXT
);

CREATE TABLE IF NOT EXISTS oauth_client (
  id TEXT PRIMARY KEY NOT NULL,
  clientId TEXT NOT NULL UNIQUE,
  clientSecret TEXT,
  clientDiscoveryId TEXT,
  disabled INTEGER DEFAULT 0,
  skipConsent INTEGER,
  enableEndSession INTEGER,
  subjectType TEXT,
  scopes TEXT,
  clientCredentialsScopes TEXT DEFAULT '[]',
  userId TEXT,
  createdAt INTEGER,
  updatedAt INTEGER,
  name TEXT,
  uri TEXT,
  icon TEXT,
  contacts TEXT,
  tos TEXT,
  policy TEXT,
  softwareId TEXT,
  softwareVersion TEXT,
  softwareStatement TEXT,
  redirectUris TEXT NOT NULL,
  postLogoutRedirectUris TEXT,
  backchannelLogoutUri TEXT,
  backchannelLogoutSessionRequired INTEGER,
  tokenEndpointAuthMethod TEXT,
  applicationType TEXT,
  jwks TEXT,
  jwksUri TEXT,
  grantTypes TEXT,
  responseTypes TEXT,
  requirePKCE INTEGER,
  dpopBoundAccessTokens INTEGER DEFAULT 0,
  referenceId TEXT,
  metadata TEXT,
  FOREIGN KEY (userId) REFERENCES user(id) ON DELETE CASCADE
);

CREATE INDEX IF NOT EXISTS oauthClient_userId_idx ON oauth_client (userId);

CREATE TABLE IF NOT EXISTS oauth_resource (
  id TEXT PRIMARY KEY NOT NULL,
  identifier TEXT NOT NULL UNIQUE,
  name TEXT NOT NULL,
  accessTokenTtl INTEGER,
  refreshTokenTtl INTEGER,
  signingAlgorithm TEXT,
  signingKeyId TEXT,
  allowedScopes TEXT,
  customClaims TEXT,
  dpopBoundAccessTokensRequired INTEGER DEFAULT 0,
  disabled INTEGER DEFAULT 0,
  createdAt INTEGER,
  updatedAt INTEGER,
  policyVersion INTEGER DEFAULT 1,
  metadata TEXT
);

CREATE TABLE IF NOT EXISTS oauth_client_resource (
  id TEXT PRIMARY KEY NOT NULL,
  clientId TEXT NOT NULL,
  resourceId TEXT NOT NULL,
  metadata TEXT,
  createdAt INTEGER,
  FOREIGN KEY (clientId) REFERENCES oauth_client(clientId) ON DELETE CASCADE,
  FOREIGN KEY (resourceId) REFERENCES oauth_resource(identifier) ON DELETE CASCADE
);

CREATE UNIQUE INDEX IF NOT EXISTS oauthClientResource_clientId_resourceId_uidx
  ON oauth_client_resource (clientId, resourceId);
CREATE INDEX IF NOT EXISTS oauthClientResource_clientId_idx
  ON oauth_client_resource (clientId);
CREATE INDEX IF NOT EXISTS oauthClientResource_resourceId_idx
  ON oauth_client_resource (resourceId);

CREATE TABLE IF NOT EXISTS oauth_refresh_token (
  id TEXT PRIMARY KEY NOT NULL,
  token TEXT NOT NULL UNIQUE,
  clientId TEXT NOT NULL,
  sessionId TEXT,
  userId TEXT NOT NULL,
  referenceId TEXT,
  authorizationCodeId TEXT,
  resources TEXT,
  requestedUserInfoClaims TEXT,
  expiresAt INTEGER NOT NULL,
  createdAt INTEGER NOT NULL,
  revoked INTEGER,
  rotated_at INTEGER,
  rotationReplayResponse TEXT,
  rotationReplayExpiresAt INTEGER,
  authTime INTEGER,
  confirmation TEXT,
  scopes TEXT NOT NULL,
  FOREIGN KEY (clientId) REFERENCES oauth_client(clientId) ON DELETE CASCADE,
  FOREIGN KEY (sessionId) REFERENCES session(id) ON DELETE SET NULL,
  FOREIGN KEY (userId) REFERENCES user(id) ON DELETE CASCADE
);

CREATE INDEX IF NOT EXISTS oauthRefreshToken_clientId_idx
  ON oauth_refresh_token (clientId);
CREATE INDEX IF NOT EXISTS oauthRefreshToken_sessionId_idx
  ON oauth_refresh_token (sessionId);
CREATE INDEX IF NOT EXISTS oauthRefreshToken_userId_idx
  ON oauth_refresh_token (userId);
CREATE INDEX IF NOT EXISTS oauthRefreshToken_authorizationCodeId_idx
  ON oauth_refresh_token (authorizationCodeId);

CREATE TABLE IF NOT EXISTS oauth_access_token (
  id TEXT PRIMARY KEY NOT NULL,
  token TEXT NOT NULL UNIQUE,
  clientId TEXT NOT NULL,
  sessionId TEXT,
  userId TEXT,
  referenceId TEXT,
  authorizationCodeId TEXT,
  resources TEXT,
  requestedUserInfoClaims TEXT,
  refreshId TEXT,
  expiresAt INTEGER NOT NULL,
  createdAt INTEGER NOT NULL,
  revoked INTEGER,
  confirmation TEXT,
  scopes TEXT NOT NULL,
  FOREIGN KEY (clientId) REFERENCES oauth_client(clientId) ON DELETE CASCADE,
  FOREIGN KEY (sessionId) REFERENCES session(id) ON DELETE SET NULL,
  FOREIGN KEY (userId) REFERENCES user(id) ON DELETE CASCADE,
  FOREIGN KEY (refreshId) REFERENCES oauth_refresh_token(id) ON DELETE CASCADE
);

CREATE INDEX IF NOT EXISTS oauthAccessToken_clientId_idx
  ON oauth_access_token (clientId);
CREATE INDEX IF NOT EXISTS oauthAccessToken_sessionId_idx
  ON oauth_access_token (sessionId);
CREATE INDEX IF NOT EXISTS oauthAccessToken_userId_idx
  ON oauth_access_token (userId);
CREATE INDEX IF NOT EXISTS oauthAccessToken_authorizationCodeId_idx
  ON oauth_access_token (authorizationCodeId);
CREATE INDEX IF NOT EXISTS oauthAccessToken_refreshId_idx
  ON oauth_access_token (refreshId);

CREATE TABLE IF NOT EXISTS oauth_consent (
  id TEXT PRIMARY KEY NOT NULL,
  clientId TEXT NOT NULL,
  userId TEXT,
  referenceId TEXT,
  resources TEXT,
  requestedUserInfoClaims TEXT,
  scopes TEXT NOT NULL,
  createdAt INTEGER NOT NULL,
  updatedAt INTEGER NOT NULL,
  FOREIGN KEY (clientId) REFERENCES oauth_client(clientId) ON DELETE CASCADE,
  FOREIGN KEY (userId) REFERENCES user(id) ON DELETE CASCADE
);

CREATE INDEX IF NOT EXISTS oauthConsent_clientId_idx ON oauth_consent (clientId);
CREATE INDEX IF NOT EXISTS oauthConsent_userId_idx ON oauth_consent (userId);

CREATE TABLE IF NOT EXISTS oauth_client_assertion (
  id TEXT PRIMARY KEY NOT NULL,
  expiresAt INTEGER NOT NULL
);
