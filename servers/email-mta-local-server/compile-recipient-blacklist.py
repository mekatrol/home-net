import csv
import sys
from pathlib import Path


def sieve_string(value):
    return '"' + value.replace("\\", "\\\\").replace('"', '\\"') + '"'


def compile_rules(source):
    yield 'require ["fileinto", "mailbox", "regex"];'
    if not source.parent.exists():
        return

    with source.open(encoding="utf-8-sig", newline="") as rules:
        rows = csv.reader(rules, strict=True)
        if next(rows, None) != ["type", "domain", "local_part"]:
            raise ValueError("expected CSV header type,domain,local_part")
        for row in rows:
            if not row:
                continue
            if len(row) != 3:
                raise ValueError(f"expected three columns on line {rows.line_num}")
            rule_type, domain, local_part = row
            if (
                rule_type not in ("exact", "regex")
                or not domain
                or "@" in domain
                or any(char.isspace() for char in domain)
                or not local_part
                or any(not char.isprintable() for char in domain + local_part)
            ):
                raise ValueError(f"invalid recipient rule on line {rows.line_num}")

            match = "is" if rule_type == "exact" else "regex"
            yield f"""
if allof (
    address :domain :is "X-Original-To" {sieve_string(domain)},
    address :localpart :{match} "X-Original-To" {sieve_string(local_part)}
) {{
    fileinto :create "Junk";
    stop;
}}"""


if __name__ == "__main__":
    try:
        script = "\n".join(compile_rules(Path(sys.argv[1]))) + "\n"
        Path(sys.argv[2]).write_text(script, encoding="utf-8")
    except (OSError, ValueError, csv.Error) as error:
        sys.exit(f"Recipient blacklist: {error}")
