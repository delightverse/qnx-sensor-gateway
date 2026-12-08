#!/usr/bin/env bash
# Turn a CI run's report artifacts into signed release files.
#
#   scripts/prepare-release.sh <version> <qnx-x86_64.zip> <qnx-aarch64le.zip>
#
# Writes dist/<version>/ with, per architecture, the SBOM and its detached signature,
# the HTML and JSON reports and the boot-test results, plus SHA256SUMS. Upload them all
# to the GitHub release. The signing key (QSG_SIGNING_KEY, default
# ~/.config/qnx-sensor-gateway/release-key.pem) never leaves this machine; the public
# half is release-key.pub.pem in this repository, so anyone can check a release:
#
#   openssl dgst -sha256 -verify release-key.pub.pem -signature sbom-x86_64.cdx.json.sig sbom-x86_64.cdx.json
set -euo pipefail

die() { echo "error: $*" >&2; exit 2; }
[[ $# -eq 3 ]] || die "usage: $0 <version> <qnx-x86_64.zip> <qnx-aarch64le.zip>"
version=$1
repo=$(cd "$(dirname "$0")/.." && pwd)
key=${QSG_SIGNING_KEY:-$HOME/.config/qnx-sensor-gateway/release-key.pem}
pub=$repo/release-key.pub.pem
[[ -f $key ]] || die "signing key not found: $key"
[[ -f $pub ]] || die "public key not found: $pub"
command -v unzip >/dev/null || die "unzip not found"

dist=$repo/dist/$version
rm -rf "$dist" && mkdir -p "$dist"
for pair in "x86_64:$2" "aarch64le:$3"; do
  arch=${pair%%:*}; zip=${pair#*:}
  [[ -f $zip ]] || die "no such file: $zip"
  tmp=$(mktemp -d)
  unzip -q "$zip" -d "$tmp"
  for f in sbom.cdx.json report.html report.json boot-test.xml; do
    src=$(find "$tmp" -name "$f" | head -1)
    [[ -n $src ]] || die "$zip has no $f"
    base=${f%%.*}; ext=${f#*.}
    cp "$src" "$dist/$base-$arch.$ext"
  done
  rm -rf "$tmp"
  sbom=$dist/sbom-$arch.cdx.json
  openssl dgst -sha256 -sign "$key" -out "$sbom.sig" "$sbom"
  openssl dgst -sha256 -verify "$pub" -signature "$sbom.sig" "$sbom" >/dev/null \
    || die "signature check failed for $sbom: does release-key.pub.pem match the key?"
done
(cd "$dist" && sha256sum -- * > SHA256SUMS)
echo "Release files in $dist:"
ls -1 "$dist"
