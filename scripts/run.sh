#!/usr/bin/env bash
#
# Build and run PortalByte in Docker, then remove the container when it stops.
#
#   ./scripts/run.sh [dev|prod] [options]
#
# The container is always removed on exit (Ctrl+C, error, normal stop). The image is kept
# so the next start is fast, unless --remove-image is given.
#
# In dev mode the Cloudflare Worker API (cloud/) is started on the host as well and stopped
# with the container, unless --no-worker is given.

set -Eeuo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
CONTAINER_NAME="emulators-collection-run"

MODE="dev"
PORT=""
OPEN_BROWSER=0
REMOVE_IMAGE=0
START_WORKER=1

usage() {
  cat <<'EOF'
Usage: scripts/run.sh [dev|prod] [options]

Modes:
  dev                 Vite development server with hot reload (default, port 5173)
                      plus the Worker API on http://localhost:8787
  prod                Static site served by nginx (port 8080)

Options:
  -p, --port PORT     Port to publish on the host
  -o, --open          Open the app in the default browser once it is ready
      --remove-image  Also remove the Docker image on exit
      --no-worker     Dev mode: do not start the Worker API (run it yourself)
  -h, --help          Show this help

Examples:
  scripts/run.sh
  scripts/run.sh --open --port 3000
  scripts/run.sh prod --remove-image
EOF
}

log() { printf '\033[1;36m==>\033[0m %s\n' "$*"; }
die() {
  printf '\033[1;31merror:\033[0m %s\n' "$*" >&2
  exit 1
}

while (($#)); do
  case "$1" in
    dev | prod) MODE="$1" ;;
    -p | --port)
      [[ $# -ge 2 ]] || die "$1 needs a value"
      PORT="$2"
      shift
      ;;
    --port=*) PORT="${1#*=}" ;;
    -o | --open) OPEN_BROWSER=1 ;;
    --remove-image) REMOVE_IMAGE=1 ;;
    --no-worker) START_WORKER=0 ;;
    -h | --help)
      usage
      exit 0
      ;;
    *)
      usage >&2
      die "unknown argument: $1"
      ;;
  esac
  shift
done

if [[ "$MODE" == "prod" ]]; then
  IMAGE="emulators-collection:prod"
  CONTAINER_PORT=8080
else
  IMAGE="emulator-collection"
  CONTAINER_PORT=5173
fi
PORT="${PORT:-$CONTAINER_PORT}"
[[ "$PORT" =~ ^[0-9]+$ ]] && ((PORT >= 1 && PORT <= 65535)) || die "invalid port: $PORT"
URL="http://localhost:${PORT}"

command -v docker >/dev/null 2>&1 || die "docker is not installed or not in PATH"
docker info >/dev/null 2>&1 || die "the Docker daemon is not running (or you lack permission to use it)"

OPENER_PID=""
WORKER_PID=""

stop_worker() {
  [[ -n "$WORKER_PID" ]] || return 0
  # The Worker was started in its own session, so signal the whole group (npm, wrangler, workerd).
  kill -- "-$WORKER_PID" 2>/dev/null || kill "$WORKER_PID" 2>/dev/null || true
  wait "$WORKER_PID" 2>/dev/null || true
  WORKER_PID=""
}

cleanup() {
  local status=$?
  trap - EXIT INT TERM
  if [[ -n "$OPENER_PID" ]]; then
    kill "$OPENER_PID" 2>/dev/null || true
  fi
  stop_worker
  log "Cleaning up"
  docker rm -f "$CONTAINER_NAME" >/dev/null 2>&1 || true
  if ((REMOVE_IMAGE)); then
    docker image rm -f "$IMAGE" >/dev/null 2>&1 || true
  fi
  exit "$status"
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM

build_image() {
  if docker buildx version >/dev/null 2>&1; then
    docker buildx build --load "$@"
  else
    DOCKER_BUILDKIT=1 docker build "$@"
  fi
}

wait_then_open() {
  local opener=""
  if command -v xdg-open >/dev/null 2>&1; then
    opener="xdg-open"
  elif command -v open >/dev/null 2>&1; then
    opener="open"
  else
    log "No browser opener found, open ${URL} manually"
    return 0
  fi
  command -v curl >/dev/null 2>&1 || {
    log "curl is missing, open ${URL} manually"
    return 0
  }
  for _ in $(seq 1 120); do
    if curl -fsS -o /dev/null "$URL" 2>/dev/null; then
      "$opener" "$URL" >/dev/null 2>&1 || true
      return 0
    fi
    sleep 1
  done
}

# Start the Worker API (cloud/) on the host. It listens on all interfaces so that the Vite
# container can reach it through host.docker.internal.
start_worker() {
  command -v npm >/dev/null 2>&1 || die "npm is required to start the Worker (or use --no-worker)"
  [[ -f cloud/.dev.vars ]] ||
    die "cloud/.dev.vars is missing: cp cloud/.dev.vars.example cloud/.dev.vars and fill in the secrets"
  local key value
  for key in BETTER_AUTH_SECRET APP_ORIGIN BETTER_AUTH_URL GOOGLE_CLIENT_ID GOOGLE_CLIENT_SECRET; do
    value="$(sed -n "s/^${key}=//p" cloud/.dev.vars | tail -n 1 | tr -d "\"' \r")"
    if [[ -z "$value" || "$value" == replace-with-* ]]; then
      die "cloud/.dev.vars: ${key} is missing, empty or still a placeholder"
    fi
  done
  if [[ ! -d cloud/node_modules ]]; then
    log "Installing the Worker dependencies"
    npm --prefix cloud install --no-audit --no-fund
  fi
  log "Applying the local D1 migrations"
  npm --prefix cloud run db:migrate:local </dev/null >/dev/null ||
    die "the local D1 migrations failed (run 'npm --prefix cloud run db:migrate:local' to see why)"
  log "Starting the Worker on http://localhost:8787"
  if command -v setsid >/dev/null 2>&1; then
    setsid npm --prefix cloud run dev:docker > >(sed -u 's/^/[worker] /') 2>&1 &
  else
    npm --prefix cloud run dev:docker > >(sed -u 's/^/[worker] /') 2>&1 &
  fi
  WORKER_PID=$!
}

cd "$ROOT_DIR"

# A leftover container from a previous crashed run would block the name and the port.
docker rm -f "$CONTAINER_NAME" >/dev/null 2>&1 || true

if [[ "$MODE" == "prod" ]]; then
  IMAGE="emulators-collection:prod"
  log "Building the production image (${IMAGE})"
  build_image --target production -t "$IMAGE" .
else
  log "Building the development image (${IMAGE})"
  build_image -t "$IMAGE" .
fi
TTY_FLAGS=()
if [[ -t 0 && -t 1 ]]; then
  TTY_FLAGS=(-it)
fi

# In dev mode Vite runs inside the container, so "localhost" there is not the host. Point the
# /api proxy at the Worker running on the host (started above, or `npm run dev:docker` in cloud/ with --no-worker).
DEV_FLAGS=()
if [[ "$MODE" == "dev" ]]; then
  DEV_FLAGS=(
    --add-host=host.docker.internal:host-gateway
    -e "VITE_DEV_API_ORIGIN=${VITE_DEV_API_ORIGIN:-http://host.docker.internal:8787}"
  )
fi

if [[ "$MODE" == "dev" ]] && ((START_WORKER)); then
  start_worker
fi

if ((OPEN_BROWSER)); then
  wait_then_open &
  OPENER_PID=$!
fi

log "Running on ${URL} (Ctrl+C to stop, the container is removed afterwards)"
docker run --rm ${TTY_FLAGS[@]+"${TTY_FLAGS[@]}"} \
  --name "$CONTAINER_NAME" \
  ${DEV_FLAGS[@]+"${DEV_FLAGS[@]}"} \
  -p "${PORT}:${CONTAINER_PORT}" \
  "$IMAGE"
