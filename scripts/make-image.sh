#!/usr/bin/env bash
# Create a fresh mkqnximage project for the product, from image/<arch>.options, and
# add sensord and gatewayd to it.
#
#   scripts/make-image.sh <new-project-dir> [arch]      # arch: x86_64 (default) or aarch64le
#
# The options file is the image's configuration under review: changes to it show up in
# pull requests like code. Run 'make ARCH=<arch>' first.
set -euo pipefail

die() { echo "error: $*" >&2; exit 2; }
[[ $# -ge 1 ]] || die "usage: $0 <new-project-dir> [arch]"
dir=$1
arch=${2:-x86_64}
repo=$(cd "$(dirname "$0")/.." && pwd)
opts=$repo/image/$arch.options
[[ -f $opts ]] || die "no options file $opts"
command -v mkqnximage >/dev/null || die "mkqnximage not found: source qnxsdp-env.sh first"

mapfile -t args < <(grep -Ev '^\s*(#|$)' "$opts")
mkdir -p "$dir"
echo "Creating image project $dir: mkqnximage ${args[*]}"
(cd "$dir" && mkqnximage "${args[@]}" --build >/dev/null)
"$repo/scripts/setup-image.sh" "$dir" "$arch"
