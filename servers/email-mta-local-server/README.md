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
5. Create your real users and aliases. The image copies the example `users.csv` and `add_users.sh` to the SSH user's home; the sample CSV is not production data. Populate the container's CSV securely and run the script there, then remove the plaintext CSV. Do not commit passwords to the repository or image. Existing IMAP accounts and aliases are not restored automatically. `add_users.sh` constructs SQL from CSV without escaping; use it only with trusted inputs or use a safer account provisioning method.
6. Test the new configuration before relying on it: check services and Postfix/Dovecot logs, sign into Roundcube, send and receive messages, exercise aliases and catch-all routes, and verify upstream queued mail. LMTP and NFS have not been integration-tested with this Unraid deployment. A functioning container is not proof that incoming delivery works.

## Startup after reboot

Docker restart policy is disabled so Docker cannot start mail while the NAS is unmounted. `create.sh` installs, enables and starts the included systemd service (using `sudo` when necessary). The service requires `/mnt/unraid-mail` and verifies the NFS source before starting. Re-running `create.sh` reuses a container only if its mounts, network, IP and restart policy match; it does not rebuild or replace a running container. After editing the Dockerfile, use `destroy.sh` and `create.sh` to rebuild the image.

`destroy.sh` stops the service automatically; stop it yourself before manually recreating the container. Check `findmnt /mnt/unraid-mail`, `docker logs mail-server`, and `systemctl status mail-server.service` after a reboot. Test reboot and NAS outage recovery before relying on the setup. If the installed systemd unit changes while already active, the updated unit takes effect next time it is restarted.

## Mail import and backup

Import archived messages through IMAP into the intended account; Roundcube displays those folders. Test a small batch including attachments and dates, and retain originals. Regularly back up both PostgreSQL and Maildir to independent storage and test restoration. A consistent offline backup requires stopping Postfix, Dovecot and PostgreSQL before copying; PostgreSQL-aware backups are an alternative. Do not delete the persistent volume or Unraid data during ordinary rebuilds.
