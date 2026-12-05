# Roundcube webmail

Roundcube serves HTTPS on port 443 and redirects HTTP on port 80 to HTTPS. It connects to Dovecot over IMAPS on port 993 and Postfix submission using STARTTLS on port 587. Sign in with the full email address and password. Messages stay on the mail server; Roundcube's SQLite volume stores preferences and contacts.

Before starting, obtain a trusted certificate for the public webmail hostname. By default the container reads `/data/etc-letsencrypt/live/<WEBMAIL_HOST>-rsa/{fullchain.pem,privkey.pem}`, following the certificate naming convention used by the reverse proxy. Mount the entire Let's Encrypt directory because the files in `live` are symlinks to `archive`. If certificates are stored on the VPS or another host, securely install and maintain a copy on the Docker host first. Override `CERT_ROOT` or `WEBMAIL_CERT_NAME` if necessary. Never commit private keys to the repository.

For the current deployment, the VPS runs Nginx directly and passes HTTPS over the VPN to Roundcube. The certificate is issued on the home Docker host using Certbot's Cloudflare DNS plugin, with credentials at `/data/certbot-secrets/cloudflare.ini`. No inbound HTTP challenge is needed. The Cloudflare token must be scoped to the zone and have DNS edit permission; keep it and its credentials file private.

## Certificate renewal

Run renewal on the home Docker host, where Docker can access the certificate and credentials paths. `renew-cert.sh` renews only `webmail.wojcik.com.au-rsa` and reloads Roundcube's Apache after a successful check, including when the certificate was not due, so a failed reload is retried on the next run. Overrides are available via `CERT_ROOT`, `CLOUDFLARE_CREDENTIALS`, `WEBMAIL_CERT_NAME`, and `CERTBOT_IMAGE`.

First test the DNS challenge with the staging CA:

```sh
sudo /opt/docker/roundcube/renew-cert.sh --dry-run
```

The dry run does not reload Apache or replace the production certificate. Then test the normal run:

```sh
sudo /opt/docker/roundcube/renew-cert.sh
```

Schedule it twice daily with `sudo crontab -e` (change the path if needed):

```cron
17 3,15 * * * /opt/docker/roundcube/renew-cert.sh >> /var/log/roundcube-cert-renew.log 2>&1
```

Check the log and certificate expiry periodically; configure monitoring for failures. Docker, network access, the token, and the running `roundcube` container are required. A stopped container causes a failed reload and is retried at the next scheduled run. This only schedules renewal after the cron entry is installed on the host.

Create `docker-network` first. Choose an unused IP and a mail hostname that resolves from Roundcube to the mail server and matches its TLS certificate:

```sh
cd servers/roundcube
MAIL_HOST="internal.wojcik.com.au" \
WEBMAIL_HOST="webmail.wojcik.com.au" \
ROUNDCUBE_IP="10.2.2.212" \
ROUNDCUBE_DES_KEY="<your-24-character-secret>" \
./create.sh
```

Generate a secret once with `openssl rand -hex 12`, save it securely, and reuse it when recreating the container. Docker administrators can inspect container environment variables, including this key. `destroy.sh` removes the container but retains `roundcube-db`; back up the volume. `ROUNDCUBE_IMAGE` overrides the upstream base image; rebuild periodically to pick up updates. See the [official image documentation](https://github.com/roundcube/roundcubemail-docker#readme).

## Remote access

Point public DNS for the webmail hostname at the VPS. Configure the VPS Nginx to pass TLS through to Roundcube on port 443; ensure its VPN route and firewall allow it to reach Roundcube on ports 443 and 80. Configure any public HTTP listener to redirect to HTTPS. Do not expose the mail server's IMAP or submission ports to the internet merely for Roundcube.

Verify from outside the home network that HTTP redirects to HTTPS, the certificate is trusted, login works, and messages can be received and sent. Check `docker logs roundcube` and the mail server logs if authentication or TLS fails. The network, DNS, proxy and certificate changes are not applied automatically by these scripts.
