from __future__ import annotations

import asyncio
import datetime
import re
from pathlib import Path
from tempfile import NamedTemporaryFile
from typing import Any

import yaml
from aiohttp import web

from watchdog_email import (
    delete_email_with_metadata,
    list_dropped_emails,
    move_dropped_email_to_processing,
)
from watchdog_logging import log
from watchdog_models import EmailConfig, normalize_email_path
from watchdog_redirects import (
    _RedirectConfigDumper,
    _quote_all_strings,
    load_redirects_config,
    normalize_redirects_config,
    save_redirects_config,
)

DEV_CORS_ALLOWED_ORIGINS = {"http://localhost:5174"}
API_CORS_ALLOWED_HEADERS = "Authorization, Content-Type, X-Admin-Token"
API_CORS_ALLOWED_METHODS = "GET, PUT, POST, OPTIONS"
EMAIL_SETTING_KEYS = (
    "drop_spam",
    "email_poller_enabled",
    "inbox_processor_enabled",
    "processing_processor_enabled",
    "processed_sender_enabled",
    "sent_cleaner_enabled",
    "dropped_cleaner_enabled",
    "metadata_cleaner_enabled",
)
EMAIL_WORKER_LABELS = {
    "email_poller": "Fetch upstream mail",
    "inbox_processor": "Move inbox to processing",
    "processing_processor": "Run mail processors",
    "processed_sender": "Forward processed mail",
    "sent_cleaner": "Clean sent mail",
    "dropped_cleaner": "Clean dropped mail",
    "metadata_cleaner": "Clean orphaned metadata",
}


class RedirectConfigStore:
    def __init__(self, path: Path):
        self._path = path
        self._lock = asyncio.Lock()
        self._cache = load_redirects_config(path)

    @property
    def path(self) -> Path:
        return self._path

    async def get(self) -> dict[str, list[dict[str, str]]]:
        async with self._lock:
            self._cache = load_redirects_config(self._path)
            return _clone_redirects(self._cache)

    async def save(self, redirects: dict[str, list[dict[str, str]]]) -> dict[str, list[dict[str, str]]]:
        async with self._lock:
            self._cache = save_redirects_config(self._path, redirects)
            return _clone_redirects(self._cache)


def create_web_app(
    web_pwd: str,
    store: RedirectConfigStore,
    email_cfg: EmailConfig | None = None,
) -> web.Application:
    app = web.Application(middlewares=[api_cors_middleware])
    app["web_pwd"] = web_pwd
    app["redirect_store"] = store
    app["email_cfg"] = email_cfg

    app.router.add_get("/api/health", api_health)
    app.router.add_get("/api/email-settings", api_get_email_settings)
    app.router.add_put("/api/email-settings", api_put_email_settings)
    app.router.add_get("/api/email-worker-status", api_get_email_worker_status)
    app.router.add_get("/api/redirects", api_get_redirects)
    app.router.add_put("/api/redirects", api_put_redirects)
    app.router.add_get("/api/dropped-emails", api_get_dropped_emails)
    app.router.add_post("/api/dropped-emails/delete", api_delete_dropped_emails)
    app.router.add_post("/api/dropped-emails/continue", api_continue_dropped_emails)

    web_dir = Path(__file__).parent / "web"
    app.router.add_get("/", serve_index)
    app.router.add_static("/assets", web_dir / "assets")
    app.router.add_get("/{tail:.*}", serve_index)
    return app


async def start_web_server(
    host: str,
    port: int,
    web_pwd: str,
    store: RedirectConfigStore,
    email_cfg: EmailConfig | None = None,
) -> None:
    app = create_web_app(web_pwd, store, email_cfg)
    runner = web.AppRunner(app)
    await runner.setup()
    site = web.TCPSite(runner, host, port)
    await site.start()
    log.info("Web server listening on http://%s:%d", host, port)
    try:
        await asyncio.Event().wait()
    finally:
        await runner.cleanup()


async def api_health(_: web.Request) -> web.Response:
    return web.json_response({"status": "ok"})


async def api_get_redirects(request: web.Request) -> web.Response:
    _require_token(request)
    store: RedirectConfigStore = request.app["redirect_store"]
    redirects = await store.get()
    return web.json_response({"redirects": _serialize_redirects_for_api(redirects)})


async def api_get_email_settings(request: web.Request) -> web.Response:
    _require_token(request)
    email_cfg = _require_email_cfg(request)
    return web.json_response(_serialize_email_settings(email_cfg))


async def api_put_email_settings(request: web.Request) -> web.Response:
    _require_token(request)
    email_cfg = _require_email_cfg(request)
    payload = await request.json()
    updates: dict[str, bool] = {}
    for key in EMAIL_SETTING_KEYS:
        raw_value = payload.get(key)
        if raw_value is None:
            continue
        if not isinstance(raw_value, bool):
            raise web.HTTPBadRequest(reason=f"'{key}' must be a boolean")
        updates[key] = raw_value
    if not updates:
        raise web.HTTPBadRequest(reason="No email settings provided")

    for key, value in updates.items():
        setattr(email_cfg, key, value)
    if email_cfg.config_path:
        _save_email_settings(Path(email_cfg.config_path), updates)
    log.info("Email config settings updated via web UI: %s", updates)
    return web.json_response(_serialize_email_settings(email_cfg))


async def api_get_email_worker_status(request: web.Request) -> web.Response:
    _require_token(request)
    email_cfg = _require_email_cfg(request)
    return web.json_response({"workers": _build_email_worker_status(email_cfg)})


async def api_put_redirects(request: web.Request) -> web.Response:
    _require_token(request)
    payload = await request.json()
    redirects = payload.get("redirects")
    if not isinstance(redirects, list):
        raise web.HTTPBadRequest(reason="'redirects' must be a list")

    normalized_payload = _normalize_redirects_payload(redirects)
    store: RedirectConfigStore = request.app["redirect_store"]
    current = await store.get()
    current_rule_count = _count_rules(current)
    new_rule_count = _count_rules(normalized_payload)
    if current_rule_count > 0 and new_rule_count == 0:
        raise web.HTTPBadRequest(
            reason=(
                "Refusing to remove all redirect rules at once. "
                "Reload the current config before saving."
            )
        )
    saved = await store.save(normalized_payload)
    log.info(
        "Email config redirects updated via web UI: %d catchall destinations",
        len(saved),
    )
    return web.json_response({"redirects": _serialize_redirects_for_api(saved)})


async def api_get_dropped_emails(request: web.Request) -> web.Response:
    _require_token(request)
    email_cfg = _require_email_cfg(request)
    dropped_emails = list_dropped_emails(email_cfg)
    return web.json_response({"emails": dropped_emails})


async def api_delete_dropped_emails(request: web.Request) -> web.Response:
    _require_token(request)
    email_cfg = _require_email_cfg(request)
    payload = await request.json()
    filenames = payload.get("filenames")
    if not isinstance(filenames, list):
        raise web.HTTPBadRequest(reason="'filenames' must be a list")

    dropped_dir = Path(email_cfg.store_dir) / normalize_email_path(email_cfg.username) / "dropped"
    deleted: list[str] = []
    skipped: list[str] = []
    seen: set[str] = set()
    for raw_name in filenames:
        if not isinstance(raw_name, str):
            continue
        filename = raw_name.strip()
        if not filename or filename in seen:
            continue
        seen.add(filename)

        candidate = dropped_dir / filename
        if candidate.suffix != ".eml" or candidate.parent != dropped_dir:
            skipped.append(filename)
            continue
        if delete_email_with_metadata(candidate):
            deleted.append(filename)
        else:
            skipped.append(filename)

    if deleted:
        log.info("Dropped emails deleted via web UI: %s", deleted)

    return web.json_response({"deleted": deleted, "skipped": skipped})


async def api_continue_dropped_emails(request: web.Request) -> web.Response:
    _require_token(request)
    email_cfg = _require_email_cfg(request)
    payload = await request.json()
    filenames = payload.get("filenames")
    if not isinstance(filenames, list):
        raise web.HTTPBadRequest(reason="'filenames' must be a list")

    continued: list[str] = []
    skipped: list[str] = []
    seen: set[str] = set()
    for raw_name in filenames:
        if not isinstance(raw_name, str):
            continue
        filename = raw_name.strip()
        if not filename or filename in seen:
            continue
        seen.add(filename)

        if move_dropped_email_to_processing(email_cfg, filename):
            continued.append(filename)
        else:
            skipped.append(filename)

    if continued:
        log.info("Dropped emails resumed via web UI: %s", continued)

    return web.json_response({"continued": continued, "skipped": skipped})


async def serve_index(_: web.Request) -> web.FileResponse:
    return web.FileResponse(
        Path(__file__).parent / "web" / "index.html",
        headers={"Cache-Control": "no-cache, no-store, must-revalidate"},
    )


@web.middleware
async def api_cors_middleware(request: web.Request, handler) -> web.StreamResponse:
    if not request.path.startswith("/api/"):
        return await handler(request)

    origin = request.headers.get("Origin")
    if request.method == "OPTIONS":
        response = web.Response(status=204)
    else:
        try:
            response = await handler(request)
        except web.HTTPException as exc:
            response = exc

    if origin in DEV_CORS_ALLOWED_ORIGINS:
        response.headers["Access-Control-Allow-Origin"] = origin
        response.headers["Access-Control-Allow-Headers"] = API_CORS_ALLOWED_HEADERS
        response.headers["Access-Control-Allow-Methods"] = API_CORS_ALLOWED_METHODS
        response.headers["Access-Control-Allow-Credentials"] = "true"
        response.headers["Vary"] = "Origin"

    return response


def _require_token(request: web.Request) -> None:
    expected = request.app["web_pwd"]
    auth_header = request.headers.get("Authorization", "")
    provided = ""
    if auth_header.startswith("Bearer "):
        provided = auth_header[7:].strip()
    if not provided:
        provided = request.headers.get("X-Admin-Token", "").strip()
    if provided != expected:
        raise web.HTTPUnauthorized(reason="Invalid web password")


def _require_email_cfg(request: web.Request) -> EmailConfig:
    email_cfg = request.app.get("email_cfg")
    if not isinstance(email_cfg, EmailConfig):
        raise web.HTTPServiceUnavailable(reason="Email features are not configured")
    return email_cfg


def _serialize_email_settings(email_cfg: EmailConfig) -> dict[str, bool]:
    return {key: bool(getattr(email_cfg, key)) for key in EMAIL_SETTING_KEYS}


def _build_email_worker_status(email_cfg: EmailConfig) -> list[dict[str, Any]]:
    base_dir = Path(email_cfg.store_dir) / normalize_email_path(email_cfg.username)
    inbox_dir = base_dir / "inbox"
    processing_dir = base_dir / "processing"
    processed_dir = base_dir / "processed"
    sent_dir = base_dir / "sent"
    dropped_dir = base_dir / "dropped"
    store_dir = Path(email_cfg.store_dir)

    sent_cutoff = _retention_cutoff(email_cfg.sent_retention_days)
    dropped_cutoff = _retention_cutoff(email_cfg.dropped_retention_days)

    return [
        _worker_status(
            "email_poller",
            email_cfg.email_poller_enabled,
            0,
            0,
            "Upstream POP3 queue is not inspected.",
        ),
        _worker_status(
            "inbox_processor",
            email_cfg.inbox_processor_enabled,
            _count_email_files(inbox_dir),
            0,
        ),
        _worker_status(
            "processing_processor",
            email_cfg.processing_processor_enabled,
            _count_email_files(processing_dir),
            _count_locked_email_files(processing_dir),
        ),
        _worker_status(
            "processed_sender",
            email_cfg.processed_sender_enabled,
            _count_email_files(processed_dir),
            0,
        ),
        _worker_status(
            "sent_cleaner",
            email_cfg.sent_cleaner_enabled,
            _count_retention_candidates(sent_dir, sent_cutoff),
            0,
        ),
        _worker_status(
            "dropped_cleaner",
            email_cfg.dropped_cleaner_enabled,
            _count_retention_candidates(dropped_dir, dropped_cutoff),
            0,
        ),
        _worker_status(
            "metadata_cleaner",
            email_cfg.metadata_cleaner_enabled,
            _count_orphaned_metadata(store_dir),
            0,
        ),
    ]


def _worker_status(
    worker_id: str,
    enabled: bool,
    pending: int,
    processing: int,
    note: str = "",
) -> dict[str, Any]:
    return {
        "id": worker_id,
        "label": EMAIL_WORKER_LABELS[worker_id],
        "enabled": bool(enabled),
        "pending": pending,
        "processing": processing,
        "idle": pending == 0 and processing == 0,
        "note": note,
    }


def _count_email_files(directory: Path) -> int:
    if not directory.exists():
        return 0
    return sum(1 for path in directory.glob("*.eml") if path.is_file())


def _count_locked_email_files(directory: Path) -> int:
    if not directory.exists():
        return 0
    return sum(1 for path in directory.glob("*.eml.locked") if path.is_file())


def _retention_cutoff(retention_days: int) -> float | None:
    if retention_days <= 0:
        return None
    return datetime.datetime.now().timestamp() - retention_days * 86400


def _count_retention_candidates(directory: Path, cutoff: float | None) -> int:
    if cutoff is None or not directory.exists():
        return 0
    return sum(
        1
        for path in directory.glob("*.eml")
        if path.is_file() and path.stat().st_mtime < cutoff
    )


def _count_orphaned_metadata(root_dir: Path) -> int:
    if not root_dir.exists():
        return 0
    count = 0
    for metadata_path in root_dir.rglob("*.eml.meta.json"):
        email_path = metadata_path.with_name(
            metadata_path.name[: -len(".meta.json")]
        )
        if not email_path.exists():
            count += 1
    return count


def _save_email_settings(path: Path, updates: dict[str, bool]) -> None:
    existing_raw: dict[str, Any] = {}
    if path.exists():
        with open(path, encoding="utf-8") as f:
            loaded = yaml.safe_load(f) or {}
        if isinstance(loaded, dict):
            existing_raw = loaded

    merged = dict(existing_raw)
    if isinstance(merged.get("email"), dict):
        email_section = dict(merged["email"])
        email_section.update(updates)
        merged["email"] = email_section
    else:
        merged.update(updates)

    path.parent.mkdir(parents=True, exist_ok=True)
    with NamedTemporaryFile(
        "w",
        encoding="utf-8",
        dir=path.parent,
        prefix=f"{path.name}.",
        suffix=".tmp",
        delete=False,
    ) as tmp:
        yaml.dump(
            _quote_all_strings(merged),
            tmp,
            Dumper=_RedirectConfigDumper,
            sort_keys=False,
            default_flow_style=False,
        )
        tmp_path = Path(tmp.name)
    tmp_path.replace(path)


def _normalize_redirects_payload(
    redirects: list[dict[str, Any]],
) -> dict[str, list[dict[str, str]]]:
    normalized_input: dict[str, list[dict[str, str]]] = {}
    for redirect in redirects:
        if not isinstance(redirect, dict):
            continue
        catchall_email = str(redirect.get("catchall_email", "")).strip().lower()
        if "@" not in catchall_email:
            continue
        rules: list[dict[str, str]] = []
        for rule in redirect.get("rules", []):
            if not isinstance(rule, dict):
                continue
            rule_type = str(rule.get("type", "")).strip().lower()
            raw_direction = rule.get("direction")
            direction = (
                raw_direction.strip().lower()
                if isinstance(raw_direction, str)
                else ""
            )
            value = str(rule.get("value", "")).strip()
            if rule_type not in {"exact", "regex"} or not value:
                continue
            if direction and direction not in {"from", "to"}:
                continue
            if rule_type == "regex":
                try:
                    re.compile(value)
                except re.error as exc:
                    raise web.HTTPBadRequest(
                        reason=f"Invalid regex for {catchall_email}: {value} ({exc})"
                    ) from exc
            normalized_rule = {"type": rule_type, "value": value}
            if direction:
                normalized_rule["direction"] = direction
            rules.append(normalized_rule)
        normalized_input[catchall_email] = rules
    return normalize_redirects_config({"redirects": normalized_input})


def _serialize_redirects_for_api(
    redirects: dict[str, list[dict[str, str]]]
) -> list[dict[str, Any]]:
    return [
        {
            "catchall_email": catchall_email,
            "rules": rules,
        }
        for catchall_email, rules in sorted(redirects.items())
    ]


def _clone_redirects(
    redirects: dict[str, list[dict[str, str]]]
) -> dict[str, list[dict[str, str]]]:
    return {
        catchall_email: [dict(rule) for rule in rules]
        for catchall_email, rules in redirects.items()
    }


def _count_rules(redirects: dict[str, list[dict[str, str]]]) -> int:
    return sum(len(rules) for rules in redirects.values())
