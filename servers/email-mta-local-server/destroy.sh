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

# Stop the unit even if it is currently waiting to restart after a failure.
if command -v systemctl >/dev/null && [ "$(systemctl show --property=LoadState --value mail-server.service 2>/dev/null || true)" = "loaded" ]; then
    echo "Stopping mail-server.service..."
    if [ "$(id -u)" -eq 0 ]; then
        systemctl stop mail-server.service
    else
        sudo systemctl stop mail-server.service
    fi
fi

# Check if the container exists
if docker ps -a --format '{{.Names}}' | grep -q "^$CONTAINER_NAME$"; then
    echo "Container '$CONTAINER_NAME' exists."
    
    # Stop the container if it is running
    if docker ps --format '{{.Names}}' | grep -q "^$CONTAINER_NAME$"; then
        echo "Stopping container '$CONTAINER_NAME'..."
        docker stop "$CONTAINER_NAME"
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
