#!/usr/bin/env bash
# Signed update manifests for unattended updates
# (src/chrome/browser/alerse_update/alerse_update_manifest.h).
#
#   tools/update_manifest.sh key KEY.pem
#       makes an Ed25519 key and prints the C++ line of its public half for
#       alerse_update_keys.h
#   tools/update_manifest.sh sign PACKAGE URL VERSION ROLLOUT OUT.json
#       writes OUT.json for PACKAGE and OUT.json.sig, signed with the PEM key
#       in $UPDATE_SIGNING_KEY
#
# Needs OpenSSL 3 (Ed25519 with -rawin).

set -euo pipefail

public_key_line() {
  # The raw key is the last 32 bytes of the DER public key.
  local bytes
  bytes=$(openssl pkey -in "$1" -pubout -outform DER | tail -c 32 |
    od -An -v -tx1 | tr -s ' \n' ' ' | sed -e 's/^ //' -e 's/ $//' -e 's/\([0-9a-f][0-9a-f]\)/0x\1,/g' -e 's/,$//')
  echo "    UpdateKey{$bytes},"
}

case "${1:-}" in
  key)
    key=$2
    [[ -e "$key" ]] && { echo "exists: $key" >&2; exit 1; }
    (umask 077 && openssl genpkey -algorithm ed25519 -out "$key")
    public_key_line "$key"
    ;;
  sign)
    package=$2 url=$3 version=$4 rollout=$5 out=$6
    [[ "$version" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] || { echo "bad version: $version" >&2; exit 1; }
    [[ "$rollout" =~ ^[0-9]+$ && "$rollout" -le 100 ]] || { echo "bad rollout: $rollout" >&2; exit 1; }
    [[ "$url" == https://github.com/* ]] || { echo "bad url: $url" >&2; exit 1; }
    : "${UPDATE_SIGNING_KEY:?the PEM private key}"
    size=$(wc -c < "$package" | tr -d ' ')
    sha256=$(sha256sum "$package" | cut -d' ' -f1)
    printf '{"version":"%s","url":"%s","size":%s,"sha256":"%s","rollout":%s}\n' \
      "$version" "$url" "$size" "$sha256" "$rollout" > "$out"
    key=$(mktemp)
    trap 'rm -f "$key"' EXIT
    printf '%s\n' "$UPDATE_SIGNING_KEY" > "$key"
    openssl pkeyutl -sign -inkey "$key" -rawin -in "$out" -out "$out.sig"
    openssl pkey -in "$key" -pubout -out "$key.pub"
    openssl pkeyutl -verify -pubin -inkey "$key.pub" -rawin -in "$out" -sigfile "$out.sig" >/dev/null
    rm -f "$key.pub"
    ;;
  *)
    sed -n '2,13p' "$0" >&2
    exit 2
    ;;
esac
