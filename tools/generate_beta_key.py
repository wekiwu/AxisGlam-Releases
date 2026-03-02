#!/usr/bin/env python3
"""
AxisGlam Beta Key Generator

Generates offline-validated beta license keys for AxisGlam.
Keys are HMAC-signed so the app can verify them without a server.

Usage:
    python generate_beta_key.py                         # default: beta tier, 90-day expiry
    python generate_beta_key.py --tier pro              # Pro-level beta key
    python generate_beta_key.py --tier enterprise       # Enterprise-level beta key
    python generate_beta_key.py --days 30               # 30-day expiry
    python generate_beta_key.py --email tester@test.com # embed email in key
    python generate_beta_key.py --days 0                # no expiration (permanent beta)
    python generate_beta_key.py --batch 10              # generate 10 keys at once

Key format: BETA-<payload_hex>-<sig_hex>
  payload = JSON: {"type":"beta","tier":"pro","exp":"2026-06-01","email":"..."}
  sig     = first 16 bytes of HMAC-SHA256(payload_hex, SIGNING_KEY) as hex (32 chars)

The signing key MUST match the one in license_manager.cpp (BETA_SIGNING_KEY).
"""

import argparse
import datetime
import hashlib
import hmac
import json
import sys

# This key MUST match BETA_SIGNING_KEY in license_manager.cpp
# It's the hex encoding of "AxisGam_Beta_Signing_Key_2026"
SIGNING_KEY = bytes.fromhex("4178697347616d5f426574615f5369676e696e675f4b65795f32303236")


def generate_beta_key(tier: str = "beta", days: int = 90, email: str = "") -> str:
    """Generate a single signed beta key."""
    payload = {"type": "beta", "tier": tier}

    if days > 0:
        exp_date = datetime.date.today() + datetime.timedelta(days=days)
        payload["exp"] = exp_date.isoformat()

    if email:
        payload["email"] = email

    # Encode payload as compact JSON -> hex
    payload_json = json.dumps(payload, separators=(",", ":"), sort_keys=True)
    payload_hex = payload_json.encode("utf-8").hex().upper()

    # Sign: HMAC-SHA256 of the hex string, take first 32 hex chars (16 bytes)
    sig = hmac.new(SIGNING_KEY, payload_hex.encode("ascii"), hashlib.sha256).hexdigest()[:32].upper()

    return f"BETA-{payload_hex}-{sig}"


def main():
    parser = argparse.ArgumentParser(description="Generate AxisGlam beta license keys")
    parser.add_argument("--tier", default="beta", choices=["beta", "standard", "pro", "enterprise"],
                        help="License tier (default: beta)")
    parser.add_argument("--days", type=int, default=90,
                        help="Days until expiration (0 = no expiry, default: 90)")
    parser.add_argument("--email", default="",
                        help="Optional email to embed in key")
    parser.add_argument("--batch", type=int, default=1,
                        help="Number of keys to generate")
    args = parser.parse_args()

    keys = []
    for i in range(args.batch):
        key = generate_beta_key(tier=args.tier, days=args.days, email=args.email)
        keys.append(key)

    if args.batch == 1:
        key = keys[0]
        print()
        print("=" * 70)
        print("  AxisGlam Beta Key")
        print("=" * 70)
        print()
        print(f"  Key:    {key}")
        print(f"  Tier:   {args.tier}")
        if args.days > 0:
            exp = datetime.date.today() + datetime.timedelta(days=args.days)
            print(f"  Expires: {exp.isoformat()} ({args.days} days)")
        else:
            print("  Expires: Never")
        if args.email:
            print(f"  Email:  {args.email}")
        print()
        print("  Paste this key into AxisGlam > Help > License Activation")
        print("=" * 70)
        print()
    else:
        print(f"\nGenerated {args.batch} beta keys (tier={args.tier}, days={args.days}):\n")
        for i, key in enumerate(keys, 1):
            print(f"  {i:3d}. {key}")
        print()


if __name__ == "__main__":
    main()
