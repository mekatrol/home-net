#!/bin/bash
set -euo pipefail

# The name of the mail container on the Docker host.
CONTAINER_NAME=mail-server

# The maximum time to wait for active SMTP sessions and queued mail to finish.
DRAIN_TIMEOUT="${MAIL_DRAIN_TIMEOUT:-300}"
if [[ ! "$DRAIN_TIMEOUT" =~ ^[1-9][0-9]{0,5}$ ]]; then
    echo 'Error: MAIL_DRAIN_TIMEOUT must be a positive number of seconds (up to six digits).' >&2
    exit 1
fi

# Look up the exact container name and let Docker errors abort the script.
running_container() {
    docker container ls -q --filter "name=^/${CONTAINER_NAME}$" --filter status=running
}

running=$(running_container)
if [ -n "$running" ]; then
    echo "Closing SMTP listeners and draining the Postfix queue (up to $DRAIN_TIMEOUT seconds)..."

    # Run the drain inside the container as root. Pass the timeout as $1.
    docker exec -i --user 0 "$CONTAINER_NAME" bash -s -- "$DRAIN_TIMEOUT" <<'DRAIN'
set -euo pipefail

# Use the container's clock and the queue directory configured in Postfix.
deadline=$((SECONDS + $1))
queue_dir=$(postconf -h queue_directory)

# Check the spool directly so held, deferred and locally submitted mail count.
queue_empty() {
    local queue pending
    for queue in "$queue_dir"/{maildrop,incoming,active,deferred,hold,corrupt}; do
        # A container that failed during startup may have no directory for this queue.
        if [ ! -e "$queue" ] && [ ! -L "$queue" ]; then
            continue
        fi
        pending=$(find "$queue" ! -type d -print -quit) || return 2
        [ -z "$pending" ] || return 1
    done
}

# Wait for existing SMTP workers to finish after closing the listeners.
smtp_sessions_running() {
    local comm name
    for comm in /proc/[0-9]*/comm; do
        if { IFS= read -r name < "$comm"; } 2>/dev/null && [ "$name" = smtpd ]; then
            return 0
        fi
    done
    return 1
}

if postfix status >/dev/null 2>&1; then
    # Save the listener configuration so it can be restored after the drain.
    master_file="$(postconf -h config_directory)/master.cf"
    backup=$(mktemp "${master_file}.drain.XXXXXX")
    cp -p -- "$master_file" "$backup"

    # On failure, restore the original configuration and resume SMTP service.
    restore_on_failure() {
        local status=$?
        if [ "$status" -ne 0 ]; then
            mv -f -- "$backup" "$master_file"
            if postfix status >/dev/null 2>&1; then
                postfix reload
            else
                postfix start
            fi
        fi
    }
    trap restore_on_failure EXIT
    trap 'exit 130' INT
    trap 'exit 143' TERM

    # Keep queue processing and LMTP delivery available while closing all Postfix TCP services.
    services=$(postconf -M | awk '$2 == "inet" { print $1 "/inet" }')
    if [ -n "$services" ]; then
        mapfile -t listeners <<< "$services"
        postconf '-M#' "${listeners[@]}"
        postfix reload
    fi

    # Request immediate delivery and wait for SMTP workers and the spool to clear.
    postqueue -f
    while smtp_sessions_running || ! queue_empty; do
        if (( SECONDS >= deadline )); then
            echo 'Error: Postfix did not drain. Keeping the container and restoring SMTP.' >&2
            exit 1
        fi
        sleep 2
    done

    # Check again after stopping Postfix in case a message arrived during the drain.
    postfix stop
    if ! queue_empty; then
        echo 'Error: mail remained after stopping Postfix. Keeping the container and restoring SMTP.' >&2
        exit 1
    fi

    # Restore the listeners on disk for the next container start.
    mv -f -- "$backup" "$master_file"
    trap - EXIT
elif ! queue_empty; then
    echo 'Error: Postfix is stopped with mail in its queue. Start Postfix and retry.' >&2
    exit 1
fi

# Stop the mailbox service before shutting down the database it uses.
service dovecot stop
service postgresql stop
DRAIN
fi

# Stop the supervisor explicitly, including when it is waiting to restart the container.
if command -v systemctl >/dev/null && [ "$(systemctl show --property=LoadState --value mail-server.service 2>/dev/null || true)" = loaded ]; then
    if [ "$(id -u)" -eq 0 ]; then
        systemctl stop mail-server.service
    else
        sudo systemctl stop mail-server.service
    fi
fi

# Stop a manually started container if systemd did not already stop it.
running=$(running_container)
if [ -n "$running" ]; then
    docker stop -t 60 "$CONTAINER_NAME"
fi
