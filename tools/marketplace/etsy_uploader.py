"""Etsy API v3 uploader — reads upload_queue.jsonl and creates draft listings.

Usage:
    # One-time OAuth setup (opens browser, stores token):
    python etsy_uploader.py auth

    # Upload all staged listings as drafts:
    python etsy_uploader.py upload --queue staged/upload_queue.jsonl

    # Upload and immediately activate (publish):
    python etsy_uploader.py upload --queue staged/upload_queue.jsonl --activate

Environment variables (or .env file next to this script):
    ETSY_API_KEY        Etsy keystring
    ETSY_API_SECRET     Etsy shared secret
    ETSY_SHOP_ID        Numeric shop ID
    ETSY_TOKEN_FILE     Path to stored OAuth token (default: .etsy_token.json)
"""

from __future__ import annotations

import argparse
import base64
import hashlib
import http.server
import json
import os
import secrets
import sys
import time
import urllib.parse
import webbrowser
from pathlib import Path
from typing import Any

# ---------------------------------------------------------------------------
# Optional: load .env next to this script
# ---------------------------------------------------------------------------

_SCRIPT_DIR = Path(__file__).resolve().parent
_ENV_FILE = _SCRIPT_DIR / ".env"


def _load_dotenv() -> None:
    if not _ENV_FILE.exists():
        return
    for raw_line in _ENV_FILE.read_text(encoding="utf-8").splitlines():
        line = raw_line.strip()
        if not line or line.startswith("#"):
            continue
        key, _, value = line.partition("=")
        key = key.strip()
        value = value.strip().strip("\"'")
        if key and value:
            os.environ.setdefault(key, value)


_load_dotenv()

# ---------------------------------------------------------------------------
# Configuration
# ---------------------------------------------------------------------------

API_KEY: str = os.environ.get("ETSY_API_KEY", "")
API_SECRET: str = os.environ.get("ETSY_API_SECRET", "")
SHOP_ID: str = os.environ.get("ETSY_SHOP_ID", "")
TOKEN_FILE: Path = Path(os.environ.get("ETSY_TOKEN_FILE", str(_SCRIPT_DIR / ".etsy_token.json")))

BASE_URL = "https://openapi.etsy.com/v3"
AUTH_URL = "https://www.etsy.com/oauth/connect"
TOKEN_URL = "https://api.etsy.com/v3/public/oauth/token"
REDIRECT_PORT = 41920
REDIRECT_URI = f"http://localhost:{REDIRECT_PORT}/callback"

# Required OAuth scopes for listing management
SCOPES = [
    "listings_w",
    "listings_r",
    "shops_r",
]

# ---------------------------------------------------------------------------
# HTTP helpers (stdlib only — no requests/httpx dependency)
# ---------------------------------------------------------------------------

import urllib.request
import urllib.error
import ssl


def _api_request(
    method: str,
    url: str,
    *,
    headers: dict[str, str] | None = None,
    body: bytes | None = None,
    content_type: str | None = None,
    files: dict[str, tuple[str, bytes, str]] | None = None,
) -> dict[str, Any]:
    """Perform an HTTPS request and return parsed JSON."""

    ctx = ssl.create_default_context()
    all_headers = dict(headers or {})

    if files:
        boundary = f"----EtsyUploader{secrets.token_hex(8)}"
        parts: list[bytes] = []
        # Include any plain fields from body as JSON if needed
        for field_name, (filename, data, mime) in files.items():
            parts.append(f"--{boundary}\r\n".encode())
            parts.append(
                f'Content-Disposition: form-data; name="{field_name}"; '
                f'filename="{filename}"\r\n'.encode()
            )
            parts.append(f"Content-Type: {mime}\r\n\r\n".encode())
            parts.append(data)
            parts.append(b"\r\n")
        parts.append(f"--{boundary}--\r\n".encode())
        body = b"".join(parts)
        all_headers["Content-Type"] = f"multipart/form-data; boundary={boundary}"
    elif body and content_type:
        all_headers["Content-Type"] = content_type

    req = urllib.request.Request(url, data=body, headers=all_headers, method=method)

    try:
        with urllib.request.urlopen(req, context=ctx, timeout=60) as resp:
            raw = resp.read()
            if not raw:
                return {}
            return json.loads(raw)
    except urllib.error.HTTPError as exc:
        error_body = exc.read().decode("utf-8", errors="replace")
        print(f"  API error {exc.code}: {error_body[:500]}", file=sys.stderr)
        raise


def _form_post(url: str, data: dict[str, str]) -> dict[str, Any]:
    """URL-encoded form POST (for token exchange)."""
    encoded = urllib.parse.urlencode(data).encode("utf-8")
    return _api_request("POST", url, body=encoded, content_type="application/x-www-form-urlencoded")


# ---------------------------------------------------------------------------
# OAuth 2.0 PKCE flow
# ---------------------------------------------------------------------------


def _generate_pkce() -> tuple[str, str]:
    verifier = secrets.token_urlsafe(64)[:128]
    digest = hashlib.sha256(verifier.encode("ascii")).digest()
    challenge = base64.urlsafe_b64encode(digest).rstrip(b"=").decode("ascii")
    return verifier, challenge


class _OAuthCallbackHandler(http.server.BaseHTTPRequestHandler):
    """Tiny HTTP handler that captures the OAuth redirect."""

    auth_code: str | None = None
    state: str | None = None

    def do_GET(self) -> None:  # noqa: N802
        parsed = urllib.parse.urlparse(self.path)
        params = urllib.parse.parse_qs(parsed.query)
        _OAuthCallbackHandler.auth_code = params.get("code", [None])[0]
        _OAuthCallbackHandler.state = params.get("state", [None])[0]
        self.send_response(200)
        self.send_header("Content-Type", "text/html")
        self.end_headers()
        self.wfile.write(b"<h2>Authorization complete. You can close this tab.</h2>")

    def log_message(self, format: str, *args: Any) -> None:
        pass  # suppress request logs


def _do_oauth_flow() -> dict[str, Any]:
    """Run full OAuth 2.0 PKCE flow interactively."""
    if not API_KEY or not API_SECRET:
        print("ERROR: Set ETSY_API_KEY and ETSY_API_SECRET first.", file=sys.stderr)
        sys.exit(1)

    verifier, challenge = _generate_pkce()
    state = secrets.token_urlsafe(16)

    auth_params = urllib.parse.urlencode({
        "response_type": "code",
        "client_id": API_KEY,
        "redirect_uri": REDIRECT_URI,
        "scope": " ".join(SCOPES),
        "state": state,
        "code_challenge": challenge,
        "code_challenge_method": "S256",
    })
    auth_full_url = f"{AUTH_URL}?{auth_params}"

    print(f"Opening browser for Etsy authorization...")
    print(f"  URL: {auth_full_url}")
    webbrowser.open(auth_full_url)

    server = http.server.HTTPServer(("127.0.0.1", REDIRECT_PORT), _OAuthCallbackHandler)
    print(f"Waiting for callback on port {REDIRECT_PORT}...")
    server.handle_request()
    server.server_close()

    code = _OAuthCallbackHandler.auth_code
    returned_state = _OAuthCallbackHandler.state
    if not code:
        print("ERROR: No authorization code received.", file=sys.stderr)
        sys.exit(1)
    if returned_state != state:
        print("ERROR: OAuth state mismatch — possible CSRF.", file=sys.stderr)
        sys.exit(1)

    print("Exchanging authorization code for tokens...")
    token_data = _form_post(TOKEN_URL, {
        "grant_type": "authorization_code",
        "client_id": API_KEY,
        "redirect_uri": REDIRECT_URI,
        "code": code,
        "code_verifier": verifier,
    })

    token_data["obtained_at"] = int(time.time())
    return token_data


def _refresh_token(token: dict[str, Any]) -> dict[str, Any]:
    """Refresh an expired access token."""
    refresh = token.get("refresh_token")
    if not refresh:
        print("ERROR: No refresh token available. Run 'auth' again.", file=sys.stderr)
        sys.exit(1)

    print("Refreshing access token...")
    new_token = _form_post(TOKEN_URL, {
        "grant_type": "refresh_token",
        "client_id": API_KEY,
        "refresh_token": refresh,
    })
    new_token["obtained_at"] = int(time.time())
    return new_token


def _load_token() -> dict[str, Any]:
    if not TOKEN_FILE.exists():
        print(f"ERROR: No token file at {TOKEN_FILE}. Run 'auth' first.", file=sys.stderr)
        sys.exit(1)
    return json.loads(TOKEN_FILE.read_text(encoding="utf-8"))


def _save_token(token: dict[str, Any]) -> None:
    TOKEN_FILE.write_text(json.dumps(token, indent=2), encoding="utf-8")
    print(f"Token saved to {TOKEN_FILE}")


def _get_valid_token() -> dict[str, Any]:
    """Load token, refresh if expired, save back."""
    token = _load_token()
    expires_in = token.get("expires_in", 3600)
    obtained_at = token.get("obtained_at", 0)
    if time.time() > obtained_at + expires_in - 300:
        token = _refresh_token(token)
        _save_token(token)
    return token


def _auth_headers(token: dict[str, Any]) -> dict[str, str]:
    access = token["access_token"]
    return {
        "x-api-key": API_KEY,
        "Authorization": f"Bearer {access}",
    }


# ---------------------------------------------------------------------------
# Etsy API operations
# ---------------------------------------------------------------------------


def create_draft_listing(token: dict[str, Any], listing: dict[str, Any]) -> int:
    """Create a draft listing. Returns the listing_id."""
    url = f"{BASE_URL}/application/shops/{SHOP_ID}/listings"

    # Build the listing payload per Etsy API v3 spec
    description = listing.get("description", "")
    tags = listing.get("tags", [])[:13]

    body = {
        "title": listing["title"][:140],
        "description": description[:65535],
        "price": float(listing["price"]),
        "quantity": int(listing.get("quantity", 999)),
        "taxonomy_id": _resolve_taxonomy(listing.get("taxonomy_hint", "")),
        "who_made": "i_did",
        "when_made": "2020_2025",
        "is_supply": False,
        "is_digital": True,
        "type": "download",
        "tags": tags,
        "materials": listing.get("materials", [])[:13],
        "shop_section_id": None,
        "state": "draft",
    }

    # Remove None values
    body = {k: v for k, v in body.items() if v is not None}

    headers = _auth_headers(token)
    result = _api_request(
        "POST",
        url,
        headers=headers,
        body=json.dumps(body).encode("utf-8"),
        content_type="application/json",
    )

    etsy_listing_id = result.get("listing_id")
    print(f"  Created draft listing {etsy_listing_id}: {listing['title'][:60]}...")
    return etsy_listing_id


def upload_listing_image(
    token: dict[str, Any],
    etsy_listing_id: int,
    image_path: Path,
    rank: int = 1,
) -> int | None:
    """Upload a gallery image. Returns the listing_image_id."""
    url = f"{BASE_URL}/application/shops/{SHOP_ID}/listings/{etsy_listing_id}/images"

    image_data = image_path.read_bytes()
    mime = "image/png" if image_path.suffix.lower() == ".png" else "image/jpeg"

    headers = _auth_headers(token)

    # Build multipart manually
    boundary = f"----EtsyUpload{secrets.token_hex(8)}"
    parts: list[bytes] = []

    # rank field
    parts.append(f"--{boundary}\r\n".encode())
    parts.append(b'Content-Disposition: form-data; name="rank"\r\n\r\n')
    parts.append(f"{rank}\r\n".encode())

    # image file
    parts.append(f"--{boundary}\r\n".encode())
    parts.append(
        f'Content-Disposition: form-data; name="image"; '
        f'filename="{image_path.name}"\r\n'.encode()
    )
    parts.append(f"Content-Type: {mime}\r\n\r\n".encode())
    parts.append(image_data)
    parts.append(b"\r\n")

    parts.append(f"--{boundary}--\r\n".encode())
    body = b"".join(parts)

    headers["Content-Type"] = f"multipart/form-data; boundary={boundary}"

    result = _api_request("POST", url, headers=headers, body=body)
    image_id = result.get("listing_image_id")
    print(f"    Uploaded image rank {rank}: {image_path.name} -> {image_id}")
    return image_id


def upload_listing_file(
    token: dict[str, Any],
    etsy_listing_id: int,
    file_path: Path,
    rank: int = 1,
) -> int | None:
    """Upload a digital download file. Returns the listing_file_id."""
    url = f"{BASE_URL}/application/shops/{SHOP_ID}/listings/{etsy_listing_id}/files"

    file_data = file_path.read_bytes()

    headers = _auth_headers(token)
    boundary = f"----EtsyFile{secrets.token_hex(8)}"
    parts: list[bytes] = []

    # name field
    parts.append(f"--{boundary}\r\n".encode())
    parts.append(b'Content-Disposition: form-data; name="name"\r\n\r\n')
    parts.append(f"{file_path.name}\r\n".encode())

    # rank field
    parts.append(f"--{boundary}\r\n".encode())
    parts.append(b'Content-Disposition: form-data; name="rank"\r\n\r\n')
    parts.append(f"{rank}\r\n".encode())

    # file
    parts.append(f"--{boundary}\r\n".encode())
    parts.append(
        f'Content-Disposition: form-data; name="file"; '
        f'filename="{file_path.name}"\r\n'.encode()
    )
    parts.append(b"Content-Type: application/octet-stream\r\n\r\n")
    parts.append(file_data)
    parts.append(b"\r\n")

    parts.append(f"--{boundary}--\r\n".encode())
    body = b"".join(parts)

    headers["Content-Type"] = f"multipart/form-data; boundary={boundary}"

    result = _api_request("POST", url, headers=headers, body=body)
    file_id = result.get("listing_file_id")
    print(f"    Uploaded file rank {rank}: {file_path.name} -> {file_id}")
    return file_id


def activate_listing(token: dict[str, Any], etsy_listing_id: int) -> None:
    """Set listing state to active (publish)."""
    url = f"{BASE_URL}/application/shops/{SHOP_ID}/listings/{etsy_listing_id}"
    headers = _auth_headers(token)
    body = json.dumps({"state": "active"}).encode("utf-8")
    _api_request("PATCH", url, headers=headers, body=body, content_type="application/json")
    print(f"  Listing {etsy_listing_id} activated (published).")


# ---------------------------------------------------------------------------
# Taxonomy resolution
# ---------------------------------------------------------------------------

_TAXONOMY_CACHE: dict[str, int] | None = None


def _resolve_taxonomy(hint: str) -> int:
    """Map a human-readable hint to a taxonomy_id.

    Falls back to a hardcoded table for common categories.
    The Etsy taxonomy tree is large; caching the full tree is overkill
    for a small catalog. Extend the table as needed.
    """
    known: dict[str, int] = {
        "patterns & blueprints": 69,
        "woodworking plans": 69,
        "digital plans": 69,
        "craft supplies & tools": 69,
    }
    normalized = hint.strip().lower()
    match = known.get(normalized)
    if match:
        return match
    # Default: "Craft Supplies & Tools > Patterns & How To > Patterns & Blueprints"
    return 69


# ---------------------------------------------------------------------------
# Queue processing
# ---------------------------------------------------------------------------


def process_queue(queue_path: Path, activate: bool = False) -> None:
    """Read upload_queue.jsonl, create listings, upload assets."""
    if not SHOP_ID:
        print("ERROR: Set ETSY_SHOP_ID.", file=sys.stderr)
        sys.exit(1)

    token = _get_valid_token()

    lines = queue_path.read_text(encoding="utf-8").strip().splitlines()
    records = [json.loads(line) for line in lines if line.strip()]

    staged_root = queue_path.parent
    results: list[dict[str, Any]] = []

    for record in records:
        status = record.get("status", "")
        if status != "staged":
            print(f"Skipping {record.get('listing_id')} (status={status})")
            continue

        listing_id = record.get("listing_id", "unknown")
        slug = record.get("slug", listing_id)
        listing_dir = staged_root / slug

        print(f"\n{'='*60}")
        print(f"Processing: {listing_id}")

        # 1. Create draft listing
        try:
            etsy_id = create_draft_listing(token, record)
        except Exception as exc:
            print(f"  FAILED to create listing: {exc}", file=sys.stderr)
            results.append({"listing_id": listing_id, "status": "error", "error": str(exc)})
            continue

        # 2. Upload gallery images
        gallery = record.get("gallery_images", [])
        for rank, img_rel in enumerate(gallery, start=1):
            img_path = listing_dir / img_rel
            if not img_path.exists():
                # Try relative to staged root
                img_path = staged_root / slug / img_rel
            if img_path.exists():
                try:
                    upload_listing_image(token, etsy_id, img_path, rank=rank)
                except Exception as exc:
                    print(f"    WARN: image upload failed: {exc}", file=sys.stderr)
            else:
                print(f"    WARN: image not found: {img_rel}")

        # 3. Upload digital files
        digital = record.get("digital_files", [])
        for rank, file_rel in enumerate(digital, start=1):
            file_path = listing_dir / file_rel
            if not file_path.exists():
                file_path = staged_root / slug / file_rel
            if file_path.exists():
                try:
                    upload_listing_file(token, etsy_id, file_path, rank=rank)
                except Exception as exc:
                    print(f"    WARN: file upload failed: {exc}", file=sys.stderr)
            else:
                print(f"    WARN: digital file not found: {file_rel}")

        # 4. Optionally activate
        if activate:
            try:
                activate_listing(token, etsy_id)
            except Exception as exc:
                print(f"    WARN: activation failed: {exc}", file=sys.stderr)

        results.append({
            "listing_id": listing_id,
            "etsy_listing_id": etsy_id,
            "status": "active" if activate else "draft",
            "images_uploaded": len(gallery),
            "files_uploaded": len(digital),
        })

    # Write results
    results_path = staged_root / "upload_results.json"
    results_path.write_text(json.dumps(results, indent=2), encoding="utf-8")
    print(f"\n{'='*60}")
    print(f"Done. {len(results)} listings processed.")
    print(f"Results saved to {results_path}")


# ---------------------------------------------------------------------------
# CLI
# ---------------------------------------------------------------------------


def main() -> None:
    parser = argparse.ArgumentParser(
        description="Etsy API v3 listing uploader for AxisGlam marketplace pipeline."
    )
    sub = parser.add_subparsers(dest="command")

    # auth subcommand
    sub.add_parser("auth", help="Run OAuth 2.0 PKCE flow and store token.")

    # upload subcommand
    upload_parser = sub.add_parser("upload", help="Upload listings from queue file.")
    upload_parser.add_argument(
        "--queue",
        type=Path,
        required=True,
        help="Path to upload_queue.jsonl (from pipeline prepare step).",
    )
    upload_parser.add_argument(
        "--activate",
        action="store_true",
        help="Publish listings immediately instead of leaving as drafts.",
    )

    args = parser.parse_args()

    if args.command == "auth":
        if not API_KEY:
            print("ERROR: Set ETSY_API_KEY environment variable.", file=sys.stderr)
            sys.exit(1)
        token = _do_oauth_flow()
        _save_token(token)
        print("OAuth setup complete.")

    elif args.command == "upload":
        if not args.queue.exists():
            print(f"ERROR: Queue file not found: {args.queue}", file=sys.stderr)
            sys.exit(1)
        process_queue(args.queue, activate=args.activate)

    else:
        parser.print_help()


if __name__ == "__main__":
    main()
