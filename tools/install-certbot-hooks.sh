#!/usr/bin/env bash
#
# install-certbot-hooks.sh — let certbot renew a standalone cert while this
# project's nginx container holds port 80.
#
# The problem: Step 5 of SetupServer.md gets the cert with
# `certbot certonly --standalone`, and certbot remembers that. Every renewal
# then tries to start its own web server on port 80 for the challenge, but
# docker-compose.yml's nginx publishes 80 itself, so each attempt fails with
# "Could not bind TCP port 80" -- quietly, every day, until the cert expires
# and every browser and WASM player is cut off (this happened to the
# project's own server on 2026-12-01 after a month of failed renewals).
#
# The fix: two hook scripts in certbot's renewal-hooks directories, which
# certbot runs around every renewal it actually attempts -- from its own
# systemd timer, from tools/update-server.sh, or from a manual
# `certbot renew`:
#   pre/frozen-bubble-nginx.sh   stops the nginx container, freeing port 80
#   post/frozen-bubble-nginx.sh  runs tools/link-fb-certs.sh, which relinks
#                                docker/ssl/*.pem and recreates nginx so it
#                                serves the new cert
# Certbot runs the post hook whether the renewal succeeded or not, so a
# failed renewal still brings nginx back. Neither runs on the days nothing is
# due. Each renewal (every two to three months) cuts browser players off for
# the few seconds the challenge takes; native players on 1511 never notice.
#
# Idempotent: rewrites both hooks each run, so it is safe to call from
# update-server.sh every time, which picks up a moved checkout or a changed
# domain.
#
# Usage:
#   sudo tools/install-certbot-hooks.sh yourdomain.com
#   FROZEN_BUBBLE_REPO=/path/repo sudo tools/install-certbot-hooks.sh yourdomain.com

set -euo pipefail

die() { echo "ERROR: $*" >&2; exit 1; }

DOMAIN="${1:-}"
[ -n "$DOMAIN" ] || die "usage: $0 <domain>  (e.g. $0 yourdomain.com)"

REPO_DIR="${FROZEN_BUBBLE_REPO:-$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)}"
COMPOSE_DIR="$REPO_DIR/docker"
LINK_CERTS="$REPO_DIR/tools/link-fb-certs.sh"
HOOKS_DIR="${CERTBOT_HOOKS_DIR:-/etc/letsencrypt/renewal-hooks}"

[ "$(id -u)" -eq 0 ] || die "run as root (sudo) -- $HOOKS_DIR is root-only"
[ -d "$COMPOSE_DIR" ] || die "compose dir not found: $COMPOSE_DIR (set FROZEN_BUBBLE_REPO?)"
[ -x "$LINK_CERTS" ] || die "missing or not executable: $LINK_CERTS"

mkdir -p "$HOOKS_DIR/pre" "$HOOKS_DIR/post"

# printf %q quotes the paths and domain for the generated shell scripts.
cat > "$HOOKS_DIR/pre/frozen-bubble-nginx.sh" <<EOF
#!/bin/bash
# Installed by frozen-bubble-sdl3 tools/install-certbot-hooks.sh: frees
# port 80 for certbot's standalone challenge.
cd $(printf '%q' "$COMPOSE_DIR") && docker compose stop nginx
EOF

cat > "$HOOKS_DIR/post/frozen-bubble-nginx.sh" <<EOF
#!/bin/bash
# Installed by frozen-bubble-sdl3 tools/install-certbot-hooks.sh: relinks
# the cert and brings nginx back, whether the renewal succeeded or not.
FROZEN_BUBBLE_REPO=$(printf '%q' "$REPO_DIR") exec $(printf '%q' "$LINK_CERTS") $(printf '%q' "$DOMAIN")
EOF

chmod 755 "$HOOKS_DIR/pre/frozen-bubble-nginx.sh" "$HOOKS_DIR/post/frozen-bubble-nginx.sh"
echo "installed: $HOOKS_DIR/pre/frozen-bubble-nginx.sh"
echo "installed: $HOOKS_DIR/post/frozen-bubble-nginx.sh"
echo "check with: sudo certbot renew --dry-run --no-random-sleep-on-renew"
