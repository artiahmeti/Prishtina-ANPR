#!/usr/bin/env python3
"""Create one random operator bearer token and its deployable digest record."""
import argparse
import hashlib
import json
import secrets

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("subject", help="stable operator identity, not a person's password")
parser.add_argument("role", choices=("reviewer", "supervisor", "auditor", "legal_admin", "system_admin"))
args = parser.parse_args()
token = secrets.token_urlsafe(32)
record = {args.subject: {"role": args.role, "sha256": hashlib.sha256(token.encode()).hexdigest()}}
print("Save this token in the operator's approved password manager; it will not be shown again:")
print(token)
print("\nSet ANPR_API_TOKENS_JSON to this JSON (digest only):")
print(json.dumps(record, separators=(",", ":")))
