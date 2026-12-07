# qnx-sensor-gateway

A QNX 8.0 sensor gateway, built, boot-tested and audited with
[qnx-security-pipeline](https://github.com/delightverse/qnx-security-pipeline).

It is a small but complete QNX product, used to show the pipeline on someone
else's code and image, the way a team would adopt it.

> Work in progress: stage 4 of 6 (CI with the pipeline's GitHub Action).

## What it shows on QNX

| Part | QNX technology |
|---|---|
| `sensord` | A **resource manager**: `/dev/sensor/temp` is served by this process, and every `open()` and `read()` arrives as a message. A **periodic timer delivers pulses** to a sampling thread at a **real-time priority** (`SCHED_FIFO`), which also measures how late each pulse arrives |
| `gatewayd` | Serves the latest reading as JSON over HTTP (port 8080). It reads `/dev/sensor/temp` with plain `open()` and `read()`, which QNX delivers as **messages** to `sensord`: no shared memory or private protocol between the two |
| Image | Both start at boot from the image's startup snippets |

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

## Continuous integration

Every push builds the product for x86_64 and aarch64le, creates a fresh image from
[`image/<arch>.options`](image), boot-tests it on QNX in QEMU, and audits it with the
[qnx-security-pipeline GitHub Action](https://github.com/delightverse/qnx-security-pipeline)
(pinned by commit) against [`qsp-policy.toml`](qsp-policy.toml): known-exploited
vulnerabilities, secrets in the image, or high-severity hardening findings block the
release. Triage decisions live in [`qsp-vex.json`](qsp-vex.json). Reports are kept as
build artifacts for 90 days.

The QNX job runs on a self-hosted runner that holds the QNX licence, and never for pull
requests.

To build an image locally the same way:

```sh
make ARCH=x86_64 && scripts/make-image.sh ~/qnx/vms/gateway-x86 x86_64
```

## License

Apache-2.0
