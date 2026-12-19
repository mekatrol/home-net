#!/bin/bash
set -euo pipefail

SCRIPT_DIR="$(dirname "$(realpath "$0")")"

DB_NAME="maildb"
GROUP_ID="1002"

# Use the adjacent CSV for manual imports or a host-mounted file during startup.
csv_file="${1:-$SCRIPT_DIR/users.csv}"

# Validate the CSV before opening a transaction. Send passwords to PostgreSQL via
# standard input so they stay out of command arguments and deployment logs.
python3 - "$csv_file" "$DB_NAME" "$GROUP_ID" <<'PYTHON'
import csv
import io
import subprocess
import sys

csv_file, db_name, group_id = sys.argv[1:]
data = io.StringIO()
writer = csv.writer(data, quoting=csv.QUOTE_ALL, lineterminator="\n")
header = ["email", "password", "display_name", "is_catchall"]

try:
    with open(csv_file, encoding="utf-8-sig", newline="") as source:
        rows = csv.reader(source, strict=True)
        if next(rows, None) != header:
            sys.exit("User import: expected CSV header email,password,display_name,is_catchall.")
        for row in rows:
            if not row:
                continue
            if len(row) != len(header) or any(
                character in value for value in row for character in "\0\r\n"
            ):
                sys.exit(f"User import: invalid CSV row ending on line {rows.line_num}.")
            email, password, name, catchall = row
            local_part, separator, domain = email.partition("@")
            catchall = catchall.strip().lower()
            if (
                not separator or not local_part or not domain or "@" in domain
                or "/" in email or any(character.isspace() for character in email)
                or not password or catchall not in {"y", "n"}
            ):
                sys.exit(f"User import: invalid account on CSV line {rows.line_num}.")
            writer.writerow((email, password, name, catchall, domain, local_part))
except (OSError, ValueError, csv.Error):
    sys.exit("User import: unable to read a valid UTF-8 users.csv.")

# Import all rows together and preserve existing database records on redeploy.
sql = """BEGIN;
CREATE EXTENSION IF NOT EXISTS pgcrypto;
CREATE TEMP TABLE provision_users (
    email text, password text, display_name text, is_catchall text, domain text, local_part text
) ON COMMIT DROP;
COPY provision_users FROM STDIN WITH (FORMAT csv);
""" + data.getvalue() + r"""\.
INSERT INTO users (email, password, realname, maildir)
SELECT email, '{BLF-CRYPT}' || crypt(password, gen_salt('bf', 12)), display_name,
       replace(domain, '.', '_') || '_' || local_part || '/'
FROM provision_users AS input
WHERE NOT EXISTS (SELECT FROM users WHERE users.email = input.email)
ON CONFLICT (email) DO NOTHING;

INSERT INTO aliases (alias, email)
SELECT email, email FROM provision_users
ON CONFLICT (alias) DO NOTHING;

INSERT INTO transports (domain, gid, transport)
SELECT DISTINCT domain, :'mail_gid'::integer, 'virtual:' FROM provision_users
ON CONFLICT (domain) DO NOTHING;

INSERT INTO aliases (alias, email)
SELECT '@' || domain, email FROM provision_users WHERE is_catchall = 'y'
ON CONFLICT (alias) DO NOTHING;
COMMIT;
"""

result = subprocess.run(
    ["sudo", "-u", "postgres", "psql", "-Xq", "-v", "ON_ERROR_STOP=1",
     "-v", f"mail_gid={group_id}", "-d", db_name],
    input=sql,
    text=True,
    stdout=subprocess.DEVNULL,
    stderr=subprocess.DEVNULL,
)
if result.returncode:
    sys.exit("User import: PostgreSQL rejected the transaction. Check the database and PostgreSQL logs.")
print("User import complete.")
PYTHON
