#!/bin/bash
set -euo pipefail

CONTAINER_NAME=mail-server
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
CSV_FILE="$SCRIPT_DIR/recipient-blacklist.csv"

# List the installed Sieve policy, even if there are unapplied edits to the host CSV.
case "${1:-}" in
    list)
        if [ "$#" -ne 1 ]; then
            echo "Usage: $0 list" >&2
            exit 2
        fi
        exec docker exec --user 0 "$CONTAINER_NAME" cat /etc/dovecot/recipient-blacklist.sieve
        ;;
    sync)
        if [ "$#" -ne 1 ]; then
            echo "Usage: $0 sync" >&2
            exit 2
        fi
        ;;
    *)
        echo "Usage: $0 {list|sync}" >&2
        exit 2
        ;;
esac

if [ ! -f "$CSV_FILE" ]; then
    echo "Error: host policy is missing at $CSV_FILE." >&2
    exit 1
fi

# Refuse to sync a second source when a different file would take over on restart.
mounted_policy=$(docker inspect -f '{{range .Mounts}}{{if eq .Destination "/run/mail-policy"}}{{.Source}}{{end}}{{end}}' "$CONTAINER_NAME")
if [ -n "$mounted_policy" ] && ! [ "$CSV_FILE" -ef "$mounted_policy/recipient-blacklist.csv" ]; then
    echo "Error: the container mounts a different CSV at $mounted_policy/recipient-blacklist.csv." >&2
    echo 'Use the local CSV as the only policy source by removing that mount on the next container recreation.' >&2
    exit 1
fi

# Send the file as standard input. Validate and compile before stopping Dovecot.
docker exec -i --user 0 "$CONTAINER_NAME" bash -c "$(cat <<'SYNC'
set -euo pipefail
umask 077
cd /etc/dovecot

# Lock the configuration directory while comparing and replacing policy files.
exec 9< .
flock -x 9

work=$(mktemp -d .recipient-policy.XXXXXX)
trap 'rm -rf -- "$work"' EXIT
cat > "$work/recipient-blacklist.csv"
python3 /usr/local/lib/compile-recipient-blacklist.py "$work/recipient-blacklist.csv" "$work/recipient-blacklist.sieve"

# Persist even formatting-only edits to the container copy for its next startup.
if cmp -s "$work/recipient-blacklist.sieve" recipient-blacklist.sieve; then
    if [ ! -d /run/mail-policy ] && ! cmp -s "$work/recipient-blacklist.csv" recipient-blacklist.csv; then
        mv -- "$work/recipient-blacklist.csv" recipient-blacklist.csv
    fi
    echo 'Recipient policy is already up to date.'
    exit 0
fi

# Match the ownership and permissions set at container startup.
sievec "$work/recipient-blacklist.sieve"
for file in recipient-blacklist.sieve recipient-blacklist.svbin; do
    chgrp --reference="$file" "$work/$file"
    chmod --reference="$file" "$work/$file"
done

# Save the current policy so a failed service restart can be rolled back.
files=(recipient-blacklist.sieve recipient-blacklist.svbin)
if [ ! -d /run/mail-policy ]; then
    files+=(recipient-blacklist.csv)
fi
mkdir "$work/previous"
cp -p -- "${files[@]}" "$work/previous"

restore_policy() {
    if ! cp -p -- "$work/previous/"* .; then
        echo "Error: could not restore the previous policy. Backups are in /etc/dovecot/$work/previous." >&2
        trap - EXIT
        return 1
    fi
    service dovecot start 9<&-
}

# Keep the configuration lock in this script and out of the restarted daemon.
service dovecot stop 9<&-
for file in "${files[@]}"; do
    if ! mv -- "$work/$file" "$file"; then
        restore_policy
        exit 1
    fi
done
if ! service dovecot start 9<&-; then
    echo 'Error: Dovecot could not start with the new policy. Restoring the previous policy.' >&2
    restore_policy
    exit 1
fi
echo 'Recipient policy synced and Dovecot restarted.'
SYNC
)" < "$CSV_FILE"
