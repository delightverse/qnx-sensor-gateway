#!/usr/bin/env bash
# Build the product image with QNX's demo defaults hardened, and prove it.
#
#   scripts/build-image.sh [image-project]      # default: the current directory
#
# mkqnximage always reads its templates from the SDP and offers no option to leave out
# the qconn debug agent or to turn off SSH root login. So this script lets mkqnximage
# generate its build files, edits the generated copies, and builds again from them:
#
#   - qconn (QNX IDE agent, listens on the network) is not started and not shipped
#   - sshd: PermitRootLogin no; KbdInteractiveAuthentication no (with UsePAM yes,
#     keyboard-interactive would still accept passwords)
#
# It fails unless every edit took effect, so a change in a future SDP's templates cannot
# quietly undo the hardening. Every build of the image goes through this script: the one
# that is boot-tested (QSP_BUILD_CMD) and the one that is audited and shipped.
set -euo pipefail

die() { echo "build-image: $*" >&2; exit 2; }
cd "${1:-.}" || die "no such project: $1"
command -v mkqnximage >/dev/null || die "mkqnximage not found: source qnxsdp-env.sh first"

# 1. Let mkqnximage (re)generate output/build from its templates and options.
mkqnximage --build

startup=output/build/startup.sh
system=output/build/system.build
[[ -f $startup && -f $system ]] || die "mkqnximage did not generate $startup and $system"

# 2. Harden the generated files.
sed -i '/\bqconn\b/d' "$startup"
sed -i '/^bin\/qconn=/d' "$system"
sed -i 's/^PermitRootLogin .*/PermitRootLogin no/' "$system"
if grep -q '^KbdInteractiveAuthentication ' "$system"; then
  sed -i 's/^KbdInteractiveAuthentication .*/KbdInteractiveAuthentication no/' "$system"
else
  sed -i 's/^\(PasswordAuthentication .*\)$/\1\nKbdInteractiveAuthentication no/' "$system"
fi

# 3. Prove it, before building anything from these files.
! grep -q '\bqconn\b' "$startup" "$system" || die "qconn is still in the image's build files"
[[ $(grep -c '^PermitRootLogin no$' "$system") -eq 1 ]] || die "sshd_config: PermitRootLogin no not set exactly once"
[[ $(grep -c '^KbdInteractiveAuthentication no$' "$system") -eq 1 ]] || die "sshd_config: KbdInteractiveAuthentication no not set exactly once"

# 4. Build again from the edited files. No option or snippet changed since step 1, so
#    mkqnximage keeps them and only rebuilds the image.
mkqnximage --build
! grep -q '\bqconn\b' "$startup" || die "mkqnximage regenerated $startup: hardening lost"
grep -q '^PermitRootLogin no$' "$system" || die "mkqnximage regenerated $system: hardening lost"
echo "build-image: hardened image built (no qconn, no SSH root login, no keyboard-interactive passwords)"
