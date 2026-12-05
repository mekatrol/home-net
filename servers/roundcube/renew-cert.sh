#!/bin/bash
# Run on the Docker host. Optional: ./renew-cert.sh --dry-run
set -euo pipefail
export PATH="/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin"

CERT_ROOT="${CERT_ROOT:-/data/etc-letsencrypt}"
CLOUDFLARE_CREDENTIALS="${CLOUDFLARE_CREDENTIALS:-/data/certbot-secrets/cloudflare.ini}"
WEBMAIL_CERT_NAME="${WEBMAIL_CERT_NAME:-webmail.wojcik.com.au-rsa}"
CERTBOT_IMAGE="${CERTBOT_IMAGE:-certbot/dns-cloudflare:latest}"
args=()
case "${1:-}" in
    '') ;;
    --dry-run) args+=(--dry-run) ;;
    *) echo "Usage: $0 [--dry-run]" >&2; exit 2 ;;
esac
if [ "$#" -gt 1 ]; then echo "Usage: $0 [--dry-run]" >&2; exit 2; fi

# Prevent overlapping scheduled/manual runs; Certbot also maintains its own locks.
exec 9>/tmp/roundcube-cert-renew.lock
flock -n 9 || { echo 'A renewal is already running.' >&2; exit 1; }

docker run --rm \
    --mount "type=bind,src=$CERT_ROOT,dst=/etc/letsencrypt" \
    --mount "type=bind,src=$CLOUDFLARE_CREDENTIALS,dst=/cloudflare.ini,readonly" \
    "$CERTBOT_IMAGE" renew --cert-name "$WEBMAIL_CERT_NAME" \
    --non-interactive --no-random-sleep-on-renew "${args[@]}"

if [ "${1:-}" != '--dry-run' ]; then
    # Reload even when the certificate is not due: this retries a previous failed reload.
    docker exec roundcube apache2ctl graceful
    echo 'Roundcube Apache reloaded.'
fi
