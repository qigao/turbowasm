#!/usr/bin/env bash
# Real disposable Redis, isolated loopback fixture. No new CI job or skipped test.
set -euo pipefail
sudo apt-get install -y --no-install-recommends redis-server
root=$(mktemp -d "${RUNNER_TEMP:-/tmp}/turbowasm-redis.XXXXXX")
export TW_REDIS_PORT=16379 TW_REDIS_USER=twci TW_REDIS_PASSWORD=twci_redis_fixture
pid=
cleanup() {
  if [ -n "$pid" ]; then
    kill "$pid" 2>/dev/null || true
    wait "$pid" 2>/dev/null || true
  fi
  rm -rf -- "$root"
}
trap cleanup EXIT
cat > "$root/redis.conf" <<EOF
bind 127.0.0.1
port $TW_REDIS_PORT
protected-mode yes
daemonize no
logfile $root/redis.log
dir $root
save ""
appendonly no
user default off
user $TW_REDIS_USER on >$TW_REDIS_PASSWORD ~* +get +set +del +exists +hget +hset
EOF
redis-server "$root/redis.conf" &
pid=$!
# Startup readiness, authenticated actual read; failure is fatal, never a skip.
ready=0
for attempt in {1..50}; do
  if REDISCLI_AUTH="$TW_REDIS_PASSWORD" redis-cli -e -h 127.0.0.1 -p "$TW_REDIS_PORT" --user "$TW_REDIS_USER" GET twci-ready >/dev/null 2>&1; then
    ready=1; break
  fi
  sleep 0.1
done
if [ "$ready" -ne 1 ]; then
  cat "$root/redis.log" >&2
  exit 1
fi
"$@"
