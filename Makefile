# Build sensord, gatewayd and their boot tests for QNX 8.0 (source qnxsdp-env.sh first).
#   make                 # x86_64
#   make ARCH=aarch64le
ARCH    ?= x86_64
CC      := qcc -Vgcc_nto$(ARCH)
OUT     := out/$(ARCH)

# Exploit mitigations on, warnings are errors.
CFLAGS  := -std=gnu11 -O2 -Wall -Wextra -Werror -Wconversion -Wshadow \
           -fstack-protector-strong -D_FORTIFY_SOURCE=2 -fPIE
LDFLAGS := -pie -Wl,-z,relro,-z,now,-z,noexecstack

BINS  := $(OUT)/sensord $(OUT)/gatewayd $(OUT)/diagd
TESTS := $(OUT)/tests/sensord_test $(OUT)/tests/gatewayd_test $(OUT)/tests/hardening_test

.PHONY: all clean
all: $(BINS) $(TESTS)

$(OUT)/sensord: src/sensord/sensord.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $< -lc

# DEMO: planted problem, built without the mitigation flags.
$(OUT)/diagd: src/diagd/diagd.c
	@mkdir -p $(@D)
	$(CC) -O0 -o $@ $< -lsocket

# Sockets live in libsocket on QNX (io-sock).
$(OUT)/gatewayd: src/gatewayd/gatewayd.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $< -lsocket

$(OUT)/tests/gatewayd_test $(OUT)/tests/hardening_test: $(OUT)/tests/%: tests/qnx/%.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $< -lsocket

$(OUT)/tests/%: tests/qnx/%.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $< -lc

clean:
	rm -rf out
