#!/bin/bash
set -euo pipefail

# e.g. to run this script:
# DB_NAME="maildb" \
# POSTGRES_PASSWORD="postgress_pwd" \
# DB_ADMIN_NAME="db_admin" \
# DB_ADMIN_PASSWORD="admin_pwd" \
# DB_READER_NAME="db_reader" \
# DB_READER_PASSWORD="reader_pwd" \
# SSH_USER_NAME="ssh" \
# SSH_USER_PASSWORD="pwd" \
# HOSTNAME="mail.test.com" \
# MAIL_DOMAIN="test.com" \
# REQUIRE_STARTTLS="false" \
# TIMEZONE="Australia/Sydney" \
# ADDITIONAL_MY_NETWORKS="192.168.0.0/24" \
# RELAY_HOST="192.168.10.1" \
# INITIALIZE_MAIL_DB="yes" \
# MAIL_POLICY_DIR="/etc/mail-server/policy" \
# MAIL_USERS_CSV="/etc/mail-server/users.csv" \
# ./create.sh

# Check required arguments
if [ -z "$DB_NAME" ]; then
    echo "Error: DB_NAME must be defined!"
    exit 1
fi

if [ -z "$POSTGRES_PASSWORD" ]; then
    echo "Error: POSTGRES_PASSWORD must be defined!"
    exit 1
fi

if [ -z "$DB_ADMIN_NAME" ]; then
    echo "Error: DB_ADMIN_NAME must be defined!"
    exit 1
fi

if [ -z "$DB_ADMIN_PASSWORD" ]; then
    echo "Error: DB_ADMIN_PASSWORD must be defined!"
    exit 1
fi

if [ -z "$DB_READER_NAME" ]; then
    echo "Error: DB_READER_NAME must be defined!"
    exit 1
fi

if [ -z "$DB_READER_PASSWORD" ]; then
    echo "Error: DB_READER_PASSWORD must be defined!"
    exit 1
fi

if [ -z "$HOSTNAME" ]; then
    echo "Error: HOSTNAME must be defined!"
    exit 1
fi

if [ -z "$MAIL_DOMAIN" ]; then
    echo "Error: MAIL_DOMAIN must be defined!"
    exit 1
fi

if [ -z "$REQUIRE_STARTTLS" ]; then
    echo "Error: REQUIRE_STARTTLS must be defined!"
    exit 1
fi

if [ -z "$TIMEZONE" ]; then
    echo "Error: TIMEZONE must be defined!"
    exit 1
fi

if [ -z "$SSH_USER_NAME" ]; then
    echo "Error: SSH_USER_NAME must be defined!"
    exit 1
fi

if [ -z "$SSH_USER_PASSWORD" ]; then
    echo "Error: SSH_USER_PASSWORD must be defined!"
    exit 1
fi

if [ -z "$ADDITIONAL_MY_NETWORKS" ]; then
    echo "Error: ADDITIONAL_MY_NETWORKS must be defined!"
    exit 1
fi

# The name of the image that will be created with 'docker build'
IMAGE_NAME="mail-server"

# The name of the container that will be created with docker run
CONTAINER_NAME="mail-server"

# The name of the network the mail server will use
NETWORK_NAME="docker-network"

# The driver method used when creting the network if it does not already exist
NETWORK_DRIVER="ipvlan"

# The network interface card used for the network
NETWORK_PARENT="enp1s0"

# The network subnet
NETWORK_SUBNET="10.2.2.0/24"

# The network gateway
NETWORK_GATEWAY="10.2.2.1"

# Static IP address for the mail server host
CONTAINER_IP_ADDR="${CONTAINER_IP_ADDR:-10.2.2.211}"

# Mail server host name
CONTAINER_HOST_NAME="$HOSTNAME"

# The lets encrypt volume
LETS_ENCRYPT_VOLUME="/data/etc-letsencrypt:/etc/letsencrypt"

# Mount the real account CSV at startup without adding it to the image.
MAIL_USERS_CSV="${MAIL_USERS_CSV:-}"
users_mount=()
if [ -n "$MAIL_USERS_CSV" ]; then
    if [[ "$MAIL_USERS_CSV" != /* ]] || [ ! -f "$MAIL_USERS_CSV" ]; then
        echo 'Error: MAIL_USERS_CSV must be the absolute path to the host user CSV.' >&2
        exit 1
    fi
    MAIL_USERS_CSV=$(realpath -e -- "$MAIL_USERS_CSV")
    if [[ "$MAIL_USERS_CSV" == *','* ]]; then
        echo 'Error: the resolved MAIL_USERS_CSV path must not contain a comma.' >&2
        exit 1
    fi
    users_mount=(--mount "type=bind,src=$MAIL_USERS_CSV,dst=/run/mail-users.csv,readonly")
fi

# Mount the directory so the host can replace the CSV atomically between restarts.
MAIL_POLICY_DIR="${MAIL_POLICY_DIR:-}"
policy_mount=()
if [ -n "$MAIL_POLICY_DIR" ]; then
    if [[ "$MAIL_POLICY_DIR" != /* || "$MAIL_POLICY_DIR" == *','* ]] ||
       [ ! -f "$MAIL_POLICY_DIR/recipient-blacklist.csv" ]; then
        echo 'Error: MAIL_POLICY_DIR must be an absolute directory path containing recipient-blacklist.csv.' >&2
        exit 1
    fi
    MAIL_POLICY_DIR=$(realpath -e -- "$MAIL_POLICY_DIR")
    if [[ "$MAIL_POLICY_DIR" == *','* ]]; then
        echo 'Error: the resolved MAIL_POLICY_DIR path must not contain a comma.' >&2
        exit 1
    fi
    policy_mount=(--mount "type=bind,src=$MAIL_POLICY_DIR,dst=/run/mail-policy,readonly")
fi

# Never write mail to an unmounted local directory.
MAIL_MOUNT="${MAIL_MOUNT:-/mnt/unraid-mail}"
if [ "$MAIL_MOUNT" != /mnt/unraid-mail ]; then
    echo 'Error: mail-server.service requires MAIL_MOUNT=/mnt/unraid-mail.' >&2
    exit 1
fi
if ! findmnt --mountpoint "$MAIL_MOUNT" --types nfs,nfs4 >/dev/null; then
    echo "Error: $MAIL_MOUNT is not an NFS mount. Mount the Unraid share first." >&2
    exit 1
fi
if [ "$(findmnt -nro SOURCE --mountpoint "$MAIL_MOUNT")" != "nas.lan:/mnt/user/mail" ]; then
    echo "Error: $MAIL_MOUNT is not the expected nas.lan:/mnt/user/mail share." >&2
    exit 1
fi
if ! docker volume inspect mail-server-postgres >/dev/null 2>&1; then
    if [ "${INITIALIZE_MAIL_DB:-}" != "yes" ]; then
        echo 'Error: mail-server-postgres does not exist. Set INITIALIZE_MAIL_DB=yes only for a fresh database; see README.md.' >&2
        exit 1
    fi
    echo 'A new PostgreSQL volume will be initialized from the image; existing accounts will not be copied.'
fi

# Check if the network exists
if ! docker network ls --format '{{.Name}}' | grep -q "^$NETWORK_NAME$"; then
    echo "Network '$NETWORK_NAME' does not exist. Creating it..."
    docker network create --driver="$NETWORK_DRIVER" --subnet="$NETWORK_SUBNET" --gateway="$NETWORK_GATEWAY" -o parent="$NETWORK_PARENT" "$NETWORK_NAME"
else
    echo "Network '$NETWORK_NAME' already exists."
fi

if ! docker image inspect "$IMAGE_NAME" >/dev/null 2>&1; then
    echo "Image '$IMAGE_NAME' does not exist. Creating it..."
    docker build -t "$IMAGE_NAME" \
        --build-arg ADDITIONAL_MY_NETWORKS="$ADDITIONAL_MY_NETWORKS" \
        --build-arg RELAY_HOST="${RELAY_HOST:-}" \
        --build-arg DB_NAME="$DB_NAME" \
        --build-arg POSTGRES_PASSWORD="$POSTGRES_PASSWORD" \
        --build-arg DB_ADMIN_NAME="$DB_ADMIN_NAME" \
        --build-arg DB_ADMIN_PASSWORD="$DB_ADMIN_PASSWORD" \
        --build-arg DB_READER_NAME="$DB_READER_NAME" \
        --build-arg DB_READER_PASSWORD="$DB_READER_PASSWORD" \
        --build-arg SSH_USER_NAME="$SSH_USER_NAME" \
        --build-arg SSH_USER_PASSWORD="$SSH_USER_PASSWORD" \
        --build-arg HOSTNAME="$HOSTNAME" \
        --build-arg MAIL_DOMAIN="$MAIL_DOMAIN" \
        --build-arg REQUIRE_STARTTLS="$REQUIRE_STARTTLS" \
        --build-arg TIMEZONE="$TIMEZONE" \
        "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)" || exit $?
else
    echo "Image '$IMAGE_NAME' already exists."
fi

if [ "$(docker image inspect -f '{{index .Config.Labels "mail-server.recipient-blacklist"}}' "$IMAGE_NAME")" != 2 ]; then
    echo 'Error: rebuild the mail-server image to use the updated recipient blacklist. See README.md.' >&2
    exit 1
fi
if [ -n "$MAIL_USERS_CSV" ] &&
   [ "$(docker image inspect -f '{{index .Config.Labels "mail-server.user-import"}}' "$IMAGE_NAME")" != 1 ]; then
    echo 'Error: rebuild the mail-server image to enable automatic user import. See README.md.' >&2
    exit 1
fi

# Numeric IDs must continue to match existing Maildir ownership.
mail_ids=$(docker run --rm --network none --entrypoint id "$IMAGE_NAME" -u "$DB_READER_NAME")
mail_gid=$(docker run --rm --network none --entrypoint id "$IMAGE_NAME" -g "$DB_READER_NAME")
if [ "$mail_ids:$mail_gid" != "1002:1002" ]; then
    echo "Error: image mail user is $mail_ids:$mail_gid; the Unraid share requires 1002:1002." >&2
    exit 1
fi

if ! docker run --rm --network none --user 1002:1002 --entrypoint sh \
    --mount "type=bind,src=$MAIL_MOUNT,dst=/mail" "$IMAGE_NAME" -c 'test -r /mail && test -w /mail && test -x /mail'; then
    echo 'Error: mail user cannot access the NFS share.' >&2
    exit 1
fi

# Validate an existing container before handing it to systemd. Do not replace it.
if docker container inspect "$CONTAINER_NAME" >/dev/null 2>&1; then
    if [ "$(docker inspect -f '{{index .Config.Labels "mail-server.recipient-blacklist"}}' "$CONTAINER_NAME")" != 2 ]; then
        echo 'Error: recreate the existing mail-server container to use the updated recipient blacklist. See README.md.' >&2
        exit 1
    fi
    existing_mail=$(docker inspect -f '{{range .Mounts}}{{if eq .Destination "/home/mail"}}{{.Source}}{{end}}{{end}}' "$CONTAINER_NAME")
    existing_db=$(docker inspect -f '{{range .Mounts}}{{if eq .Destination "/var/lib/postgresql"}}{{.Name}}{{end}}{{end}}' "$CONTAINER_NAME")
    existing_ip=$(docker inspect -f '{{with index .NetworkSettings.Networks "docker-network"}}{{.IPAddress}}{{end}}' "$CONTAINER_NAME")
    existing_restart=$(docker inspect -f '{{.HostConfig.RestartPolicy.Name}}' "$CONTAINER_NAME")
    existing_policy=$(docker inspect -f '{{range .Mounts}}{{if eq .Destination "/run/mail-policy"}}{{.Source}}:{{.RW}}{{end}}{{end}}' "$CONTAINER_NAME")
    existing_users=$(docker inspect -f '{{range .Mounts}}{{if eq .Destination "/run/mail-users.csv"}}{{.Source}}:{{.RW}}{{end}}{{end}}' "$CONTAINER_NAME")
    if [ "$existing_users" != "${MAIL_USERS_CSV:+$MAIL_USERS_CSV:false}" ]; then
        echo 'Error: existing mail-server container has a different users CSV mount. Recreate it to change MAIL_USERS_CSV.' >&2
        exit 1
    fi
    if [ "$existing_policy" != "${MAIL_POLICY_DIR:+$MAIL_POLICY_DIR:false}" ]; then
        echo 'Error: existing mail-server container has a different policy mount. Recreate it to change MAIL_POLICY_DIR.' >&2
        exit 1
    fi
    if [ "$existing_mail" != "$MAIL_MOUNT" ] || [ "$existing_db" != mail-server-postgres ] || \
       [ "$existing_ip" != "$CONTAINER_IP_ADDR" ] || [ "$existing_restart" != no ]; then
        echo 'Error: existing mail-server container has different storage, IP, network, or restart policy. Inspect it before proceeding.' >&2
        exit 1
    fi
    echo 'Existing container has the expected storage and network; reusing it.'
else
    docker create \
        --network="$NETWORK_NAME" --restart=no \
        --ip="$CONTAINER_IP_ADDR" --name="$CONTAINER_NAME" \
        --hostname="$CONTAINER_HOST_NAME" \
        --volume="$LETS_ENCRYPT_VOLUME" \
        --volume="mail-server-postgres:/var/lib/postgresql" \
        --mount="type=bind,src=$MAIL_MOUNT,dst=/home/mail" \
        "${policy_mount[@]}" \
        "${users_mount[@]}" \
        "$IMAGE_NAME"
fi

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
if [ "$(id -u)" -eq 0 ]; then
    as_root() { "$@"; }
else
    as_root() { sudo "$@"; }
fi
if ! as_root cmp -s "$SCRIPT_DIR/mail-server.service" /etc/systemd/system/mail-server.service; then
    as_root install -m 0644 "$SCRIPT_DIR/mail-server.service" /etc/systemd/system/mail-server.service
    as_root systemctl daemon-reload
fi
as_root systemctl enable mail-server.service
as_root systemctl start mail-server.service
# Type=simple starts asynchronously. Wait for the requested import as well as Docker.
startup_attempts=15
if [ -n "$MAIL_USERS_CSV" ]; then
    startup_attempts=120
fi
for ((attempt = 1; attempt <= startup_attempts; attempt++)); do
    if docker inspect -f '{{.State.Running}}' "$CONTAINER_NAME" | grep -Fxq true; then
        if [ -z "$MAIL_USERS_CSV" ] ||
           docker exec "$CONTAINER_NAME" test -f /run/mail-users.imported 2>/dev/null; then
            break
        fi
    fi
    if [ "$attempt" -eq "$startup_attempts" ]; then
        echo 'Error: mail-server did not finish starting; check systemctl status mail-server.service and docker logs mail-server.' >&2
        exit 1
    fi
    sleep 1
done
printf 'Logs:      docker logs %q --tail=200\n' "$CONTAINER_NAME"
