#!/bin/bash
set -euo pipefail
if docker container inspect roundcube >/dev/null 2>&1; then
    docker rm -f roundcube
fi
