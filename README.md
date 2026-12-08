# qnx-sensor-gateway

> **Demo branch, never merged.** `demo/planted-problems` adds three mistakes a real team
> could ship (a debug listener on port 9000, built without exploit mitigations, and a
> password in a configuration file baked into the image) to show qnx-security-pipeline
> catching them in CI. See the branch's CI run.

A QNX 8.0 sensor gateway, built, boot-tested and audited with
[qnx-security-pipeline](https://github.com/delightverse/qnx-security-pipeline).

It is a small but complete QNX product, used to show the pipeline on someone
else's code and image, the way a team would adopt it.

> The product test for qnx-security-pipeline: built, boot-tested, hardened and released with it.

## What it shows on QNX

| Part | QNX technology |
|---|---|
| `sensord` | A **resource manager**: `/dev/sensor/temp` is served by this process, and every `open()` and `read()` arrives as a message. A **periodic timer delivers pulses** to a sampling thread at a **real-time priority** (`SCHED_FIFO`), which also measures how late each pulse arrives |
| `gatewayd` | Serves the latest reading as JSON over HTTP (port 8080). It reads `/dev/sensor/temp` with plain `open()` and `read()`, which QNX delivers as **messages** to `sensord`: no shared memory or private protocol between the two |
| Image | Both start at boot from the image's startup snippets; the image is hardened (see below) |

```
$ cat /dev/sensor/temp
temp_c=21.53 seq=1234 period_ms=100 max_late_us=870
```

```
$ curl http://<target>:8080/
{"temp_c":21.53,"seq":1234,"period_ms":100,"max_late_us":870}
```

The sensor is simulated (a slow wave around 21.5 °C) so everything runs on QEMU.

## Build and test

| | |
|---|---|
| QNX | SDP 8.0 (tested with 8.0.5), `qnxsdp-env.sh` sourced |
| Target | QEMU, x86_64 or aarch64le (`mkqnximage --type=qemu`) |
| Toolchain | `qcc` (GCC 12.2.0) |

```sh
source ~/qnx/qnx805/qnxsdp-env.sh
mkdir -p ~/qnx/vms/gateway-x86 && (cd ~/qnx/vms/gateway-x86 && mkqnximage --type=qemu --arch=x86_64 --build)
make                                                   # out/x86_64: sensord, gatewayd and tests
scripts/setup-image.sh ~/qnx/vms/gateway-x86           # add both to an image project
~/qnx-security-pipeline/scripts/boot-test.sh ~/qnx/vms/gateway-x86 out/x86_64/tests/*
```

For aarch64: `make ARCH=aarch64le`, `scripts/setup-image.sh <project> aarch64le`, and
`QSP_QEMU_TARGET=aarch64` for the boot test.

## Hardening

QNX's demo image is made for development, so the first build of this product failed its
release gate: SSH host keys baked into the image, the `qconn` debug agent started at boot
and listening on the network, and SSH root login allowed. The image is now hardened:

| Finding (qnx-security-pipeline) | Fix |
|---|---|
| 2 private keys in the image | `--sshd-pregen=no` in [`image/<arch>.options`](image): keys are created on first boot |
| `qconn` started at boot (QSP-H001, high) | removed by [`scripts/build-image.sh`](scripts/build-image.sh) |
| SSH allows root login (QSP-H002, high) | `PermitRootLogin no`, by `build-image.sh` |
| SSH accepts passwords (QSP-H003, medium) | `KbdInteractiveAuthentication no` (with `UsePAM yes`, keyboard-interactive still took passwords), by `build-image.sh` |

`mkqnximage` reads its templates from the SDP and has no options for the last three, so
`build-image.sh` edits the files it generates and builds again from them. It fails unless
every edit took effect, and every build of the image goes through it. The boot test
[`hardening_test`](tests/qnx/hardening_test.c) checks the result on the running system:
nothing answers on qconn's port, and sshd's configuration refuses root and keyboard-interactive
login.

## Continuous integration

Every push builds the product for x86_64 and aarch64le, creates a fresh hardened image from
[`image/<arch>.options`](image), boot-tests it on QNX in QEMU, removes the test programs,
and audits the image that would ship with the
[qnx-security-pipeline GitHub Action](https://github.com/delightverse/qnx-security-pipeline)
(pinned by commit) against [`qsp-policy.toml`](qsp-policy.toml): known-exploited
vulnerabilities, secrets in the image, or hardening findings rated medium or worse block the
release. Triage decisions live in [`qsp-vex.json`](qsp-vex.json). Reports are kept as
build artifacts for 90 days.

The QNX job runs on a self-hosted runner that holds the QNX licence, and never for pull
requests.

To build an image locally the same way:

```sh
make ARCH=x86_64 && scripts/make-image.sh ~/qnx/vms/gateway-x86 x86_64
# rebuild after changing the image's snippets:
scripts/build-image.sh ~/qnx/vms/gateway-x86
```

## Releases and continuous monitoring

Each release carries, per architecture, the image's SBOM (CycloneDX) with a detached
signature, the audit report (HTML and JSON) and the boot-test results, made from the CI
run of the released commit by [`scripts/prepare-release.sh`](scripts/prepare-release.sh).
Check a release's SBOM with the public key in this repository:

```sh
openssl dgst -sha256 -verify release-key.pub.pem \
  -signature sbom-x86_64.cdx.json.sig sbom-x86_64.cdx.json
```

A vulnerability published after a release is not caught by the release's own CI run, so
[`rescan.yml`](.github/workflows/rescan.yml) re-scans the latest release's SBOMs every day
on a GitHub-hosted runner, after checking their signatures. A newly known-exploited
vulnerability fails the run, and GitHub notifies the maintainers.

## License

Apache-2.0
