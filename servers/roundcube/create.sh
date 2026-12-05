#!/bin/bash
set -euo pipefail

# Example (choose an unused IP and use the mail server's TLS hostname):
# MAIL_HOST="internal.wojcik.com.au" \
# WEBMAIL_HOST="webmail.wojcik.com.au" \
# ROUNDCUBE_IP="10.2.2.212" \
# ROUNDCUBE_DES_KEY="your-24-character-secret" \
# ./create.sh
# Generate a secret with: openssl rand -hex 12
# Save the secret and reuse it when recreating the container.

# MAIL_HOST must resolve from this container to the mail server and match its TLS certificate.
: "${MAIL_HOST:?Set MAIL_HOST to the mail server certificate hostname}"
: "${WEBMAIL_HOST:?Set WEBMAIL_HOST to the HTTPS certificate hostname}"
: "${ROUNDCUBE_IP:?Set ROUNDCUBE_IP to an unused address on docker-network}"
: "${ROUNDCUBE_DES_KEY:?Set ROUNDCUBE_DES_KEY to a stable, random 24-character secret}"
if [ "${#ROUNDCUBE_DES_KEY}" -ne 24 ]; then
    echo 'ROUNDCUBE_DES_KEY must be exactly 24 characters.' >&2
    exit 1
fi

CERT_ROOT="${CERT_ROOT:-/data/etc-letsencrypt}"
WEBMAIL_CERT_NAME="${WEBMAIL_CERT_NAME:-$WEBMAIL_HOST-rsa}"
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
docker build --build-arg "ROUNDCUBE_IMAGE=${ROUNDCUBE_IMAGE:-roundcube/roundcubemail:1.6.x-apache}" -t roundcube-webmail "$SCRIPT_DIR"

# Certbot's directories are often root-only, so check from a root container.
if ! docker run --rm --network none --entrypoint sh \
    --mount "type=bind,src=$CERT_ROOT,dst=/etc/letsencrypt,readonly" \
    roundcube-webmail -c 'test -r "$1/fullchain.pem" && test -r "$1/privkey.pem"' \
    sh "/etc/letsencrypt/live/$WEBMAIL_CERT_NAME"; then
    echo "Cannot read certificate files under $CERT_ROOT/live/$WEBMAIL_CERT_NAME." >&2
    echo "Check that Certbot ran on this Docker host and that its live symlinks and archive are present." >&2
    exit 1
fi

docker run -d --restart=always --name roundcube \
    --network "${NETWORK_NAME:-docker-network}" --ip "$ROUNDCUBE_IP" \
    -e "WEBMAIL_HOST=$WEBMAIL_HOST" \
    -e "WEBMAIL_CERT_NAME=$WEBMAIL_CERT_NAME" \
    -e "ROUNDCUBEMAIL_DEFAULT_HOST=ssl://$MAIL_HOST" \
    -e ROUNDCUBEMAIL_DEFAULT_PORT=993 \
    -e "ROUNDCUBEMAIL_SMTP_SERVER=tls://$MAIL_HOST" \
    -e ROUNDCUBEMAIL_SMTP_PORT=587 \
    -e ROUNDCUBEMAIL_DB_TYPE=sqlite \
    -e "ROUNDCUBEMAIL_DES_KEY=$ROUNDCUBE_DES_KEY" \
    -v roundcube-db:/var/roundcube/db \
    -v "$CERT_ROOT:/etc/letsencrypt:ro" \
    roundcube-webmail
