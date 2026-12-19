# Mail server: fresh database and Unraid storage

The mail container stores its Maildir mailboxes on the Unraid NFS share `nas.lan:/mnt/user/mail` mounted at `/mnt/unraid-mail` on venus. PostgreSQL 16 is stored in the persistent Docker volume `mail-server-postgres`. The default container IP is `10.2.2.211`. Roundcube connects by IMAP; it doesn't need direct access to the NAS.

The legacy container stored mail and PostgreSQL inside the container. This fresh setup **does not migrate either**: mailbox accounts, password hashes, aliases, catch-all entries and domain routes must be recreated. Verify independent backups and local mail copies before discarding the legacy container. The old `/home/paul/mail-server-backup` archives contain private mail and credentials; keep them secure and copy them independently. Unraid parity and Docker volumes are not backups.

## Host prerequisites

The share must be an NFS mount from `nas.lan:/mnt/user/mail` at `/mnt/unraid-mail`, accessible to mail UID/GID `1002:1002`. The tested Unraid export has `root_squash`; the share directory is owned by `1002:1002` with mode `0750`. Set up persistent mounting in `/etc/fstab`:

```fstab
nas.lan:/mnt/user/mail /mnt/unraid-mail nfs defaults,_netdev,nofail 0 0
```

Verify `findmnt /mnt/unraid-mail` before starting. Only one mail server should write to a mailbox. If NAS or DNS is unavailable at boot, systemd may fail the startup dependency; restore the mount and manually start the service. The checks cannot prevent a runtime NFS outage; an outage may stall mail I/O.

## Fresh installation and legacy cutover

1. Verify that the archive and thick-client copies are usable. Make sure inbound mail can queue upstream during downtime. The destroy script stops the host service if installed.
2. The guard in `destroy.sh` protects legacy container data. After verifying backups and deciding to discard the old container, run `DISCARD_LEGACY_DATA=yes ./destroy.sh`. This removes the legacy container and image, not Docker volumes or Unraid files. Do not use this override if you still need to recover the original container data.
3. Check whether `docker volume inspect mail-server-postgres` reports an existing volume. Existing volumes are reused and never reset by these scripts. If one already exists, inspect it and decide what data it contains; do not remove it blindly.
4. Run `create.sh` with the intended database, SSH, domain and relay settings as shown in the script. Set `INITIALIZE_MAIL_DB=yes` only when intentionally creating a new database volume. On first container creation Docker initializes the empty named volume from the image, including its initialized PostgreSQL 16 cluster. There are initially no mailbox accounts. Later rebuilds reuse the volume; changing build arguments does not alter existing database passwords.
5. Set `MAIL_USERS_CSV` when running `create.sh` to provision your accounts and aliases automatically from the Docker host. See [Automatic user import](#automatic-user-import).
6. Test the new configuration before relying on it: check services and Postfix/Dovecot logs, sign into Roundcube, send and receive messages, exercise aliases and catch-all routes, and verify upstream queued mail. LMTP and NFS have not been integration-tested with this Unraid deployment. A functioning container is not proof that incoming delivery works.

## Automatic user import

The repository's `users.csv` is a sample. Copy it to a private location on the Docker host outside the checkout, such as `/etc/mail-server/users.csv`. Set permissions to `0600`, replace the sample rows with your accounts, and set `MAIL_USERS_CSV=/etc/mail-server/users.csv` alongside your other `create.sh` settings.

The CSV is mounted read-only at runtime. Startup runs `add_users.sh` after PostgreSQL starts and before Postfix starts. The import creates missing accounts, aliases, domain transports and catch-all entries in a single transaction. Existing passwords, aliases and routes are preserved on a rebuild or restart. Use `y` or `n` in the `is_catchall` column. Quote CSV fields that contain commas.

Rebuild the image and recreate the container to add the mount to an existing deployment. Subsequent starts read the mounted file again. Leave `MAIL_USERS_CSV` unset to skip automatic import. You can still run `add_users.sh /path/to/users.csv` inside the container for a manual import.

## Recipient blacklist

The checked-in `recipient-blacklist.csv` is a sample. On the Docker host, put your rules in `recipient-blacklist.csv` next to the Dockerfile before building, just as you would for `users.csv`. Keep the sample in Git. Docker copies the host file into the image, and the container compiles it at startup.

```csv
type,domain,local_part
exact,example.com,newsletter
regex,example.com,^promo-[0-9]+$
```

Each row matches one domain and either an exact local part or a POSIX extended regular expression. Matching is ASCII case-insensitive. Anchor a regex with `^` and `$` to match the entire local part. Quote CSV fields that contain commas. Leave only the header for an empty list.

Use `bash ./destroy.sh` and then `bash ./create.sh` with your usual settings to rebuild after editing the build-directory CSV. If you prefer to keep production rules outside the image, set `MAIL_POLICY_DIR` to a host directory containing `recipient-blacklist.csv`. The read-only mount takes precedence over the built-in copy. For a mounted policy, restart `mail-server.service` after editing the host file. Invalid configuration stops startup. Check `docker logs mail-server` if a restart fails.

Postfix uses the original SMTP recipient it received from the upstream relay. Dovecot delivers matches to the resolved mailbox's `Junk` folder and creates that folder if needed. Set Roundcube to use the same folder for Junk. Test with an exact match, a regex match, an unmatched catch-all address, and a Bcc to a matching address. Also test two recipients in one SMTP transaction to confirm each delivery uses its own original address.

If a match goes to Inbox, check that the image was rebuilt with the correct CSV or that the override directory was mounted. The built-in copy is at `/etc/dovecot/recipient-blacklist.csv` inside the container. The optional override is at `/run/mail-policy/recipient-blacklist.csv`.

### Sync rules from the Docker host

Run these commands from the deployment directory on the Docker host, using an account with Docker access. The script always uses the `recipient-blacklist.csv` next to itself, even when invoked from another directory.

```bash
./recipient-policy.sh list
# Edit recipient-blacklist.csv on the Docker host.
./recipient-policy.sh sync
./recipient-policy.sh list
```

- `list` prints the Sieve policy installed in the running container. Each rule shows its domain and local-part test. `:is` is an exact match and `:regex` is a regex match. Unsynced changes to the host CSV are visible only in the CSV.
- `sync` replaces the whole policy with the host CSV. Add rows to block recipients and delete rows to unblock them. Leave the header by itself to clear the blacklist. Repeating the same sync does not append rules or restart Dovecot.

The container validates and compiles a changed policy before stopping Dovecot. On success, only Dovecot restarts. IMAP and POP clients may briefly reconnect, and Postfix continues to accept and queue mail while LMTP is unavailable. The new rules apply to subsequent deliveries. For the default copied-file setup, the script updates the container's CSV too, so the rules survive a restart. The host CSV remains the source for future builds.

If the deployment uses `MAIL_POLICY_DIR`, the mounted CSV must be the same file as the CSV next to this script. The script refuses to sync two different sources. For a malformed CSV or regex, fix the host file and rerun `sync`. Keep the host's real rules out of Git.

## Startup after reboot

Docker restart policy is disabled so Docker cannot start mail while the NAS is unmounted. `create.sh` installs, enables and starts the included systemd service (using `sudo` when necessary). The service requires `/mnt/unraid-mail` and verifies the NFS source before starting. Re-running `create.sh` reuses a container only if its mounts, network, IP and restart policy match; it does not rebuild or replace a running container. After editing the Dockerfile, use `destroy.sh` and `create.sh` to rebuild the image.

Check `findmnt /mnt/unraid-mail`, `docker logs mail-server`, and `systemctl status mail-server.service` after a reboot. Test reboot and NAS outage recovery before relying on the setup. If the installed systemd unit changes while already active, the updated unit takes effect next time it is restarted.

## Drain and stop before a rebuild

Run `./stop.sh` on the Docker host for a standalone shutdown. `bash ./destroy.sh` calls the same script before removing the container and image. Use the same host account and Docker context you use for `create.sh`.

The script closes Postfix's SMTP and submission listeners and leaves queue processing, Dovecot and PostgreSQL available for mail already accepted. The upstream SMTP relay can queue new inbound mail during downtime. After the local queue drains, the script stops Postfix, restores its listener configuration for the next start, stops Dovecot and PostgreSQL, and stops the host service and container.

The default drain window is 300 seconds. Use `MAIL_DRAIN_TIMEOUT=600 bash ./destroy.sh` for a longer window. If mail remains queued, the script restores SMTP and keeps the container. Check `docker exec mail-server postqueue -p`, resolve or release the pending mail, and retry. If the container was already stopped, `destroy.sh` checks its spool before removing it. The Postfix spool lives in the container, so this guard also applies to deferred and held messages.

## Mail import and backup

Import archived messages through IMAP into the intended account; Roundcube displays those folders. Test a small batch including attachments and dates, and retain originals. Regularly back up both PostgreSQL and Maildir to independent storage and test restoration. A consistent offline backup requires stopping Postfix, Dovecot and PostgreSQL before copying; PostgreSQL-aware backups are an alternative. Do not delete the persistent volume or Unraid data during ordinary rebuilds.
