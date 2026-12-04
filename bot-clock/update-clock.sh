#!/bin/sh
# Transfer, build, and restart the clock over SSH.
set -eu
# Match the supplied service and the key generated for the existing clock.
host=${1:-pi@bot-clock.lan}
remote_dir=${2:-/home/pi/projects/botclock}
identity=${3:-"$HOME/.ssh/botclock_codex"}
# The path is embedded in a remote shell command, so accept only safe characters.
case "$remote_dir" in /*) ;; *) echo "Remote directory must be an absolute path." >&2; exit 1 ;; esac
case "$remote_dir" in *[!a-zA-Z0-9_./-]*) echo "Remote directory contains unsupported characters." >&2; exit 1 ;; esac
[ -f "$identity" ] || { echo "SSH key not found: $identity" >&2; exit 1; }
script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
# Build an archive first so a local tar failure cannot be hidden by a pipeline.
archive=$(mktemp "${TMPDIR:-/tmp}/botclock-update.XXXXXXXX")
trap 'rm -f "$archive"' EXIT HUP INT TERM
set -- CMakeLists.txt README.md MODE_TESTING.md update-clock.sh update-clock.ps1 native tests systemd
tar -C "$script_dir" -cf "$archive" "$@"
# The archive occupies standard input, so build before opening a separate
# interactive session for the service restart.
ssh -i "$identity" -o IdentitiesOnly=yes -o PasswordAuthentication=no -o KbdInteractiveAuthentication=no "$host" "mkdir -p '$remote_dir' && tar -xf - -C '$remote_dir' && cd '$remote_dir' && cmake -S . -B build-botclock -DBUILD_TESTING=ON -DCMAKE_BUILD_TYPE=Release && cmake --build build-botclock --clean-first -j2 && ctest --test-dir build-botclock --output-on-failure" < "$archive"
ssh -t -i "$identity" -o IdentitiesOnly=yes -o PasswordAuthentication=no -o KbdInteractiveAuthentication=no "$host" "sudo systemctl restart botclock.service && systemctl is-active --quiet botclock.service"
echo "BotClock updated and service is active."
