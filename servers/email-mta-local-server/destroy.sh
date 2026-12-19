#!/bin/bash
set -euo pipefail

# Name of the container
CONTAINER_NAME="mail-server"

# Name of the image
IMAGE_NAME="mail-server"

# Refuse to discard unmounted legacy data unless explicitly requested.
if docker container inspect "$CONTAINER_NAME" >/dev/null 2>&1; then
    for destination in /var/lib/postgresql /home/mail; do
        if [ "${DISCARD_LEGACY_DATA:-}" != "yes" ] && ! docker inspect "$CONTAINER_NAME" --format '{{range .Mounts}}{{println .Destination}}{{end}}' | grep -Fxq "$destination"; then
            echo "Refusing to remove $CONTAINER_NAME: $destination is not persistent. To discard legacy data after verifying backups, set DISCARD_LEGACY_DATA=yes. See README.md." >&2
            exit 1
        fi
    done
fi

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
"$SCRIPT_DIR/stop.sh"

# A previously stopped container can still have queued mail in its writable layer.
if docker container inspect "$CONTAINER_NAME" >/dev/null 2>&1; then
    # List the parent once because a failed startup may leave some queues absent.
    if ! docker cp "$CONTAINER_NAME:/var/spool/." - | tar -tf - | awk '
        { sub(/^\.\//, ""); sub(/^spool\//, "") }
        $0 == "postfix" { pending = 1 }
        /^postfix\/(maildrop|incoming|active|deferred|hold|corrupt)(\/|$)/ &&
            !/\/$/ { pending = 1 }
        END { exit pending }
    '; then
        echo 'Error: the Postfix queue contains files or could not be verified. Container kept.' >&2
        exit 1
    fi

    # Remove the container
    echo "Removing container '$CONTAINER_NAME'..."
    docker rm "$CONTAINER_NAME"
else
    echo "Container '$CONTAINER_NAME' does not exist."
fi

# Check if the image exists and remove it
if docker images -q "$IMAGE_NAME" | grep -q "\w"; then
    echo "Removing image '$IMAGE_NAME'..."
    docker rmi "$IMAGE_NAME"
else
    echo "Image '$IMAGE_NAME' does not exist."
fi
