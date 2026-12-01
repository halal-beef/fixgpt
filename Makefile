CROSS_COMPILE ?= aarch64-linux-gnu-
CC             = $(CROSS_COMPILE)gcc
X86_64_CC     ?= x86_64-linux-gnu-gcc
CFLAGS        ?= -static -O2 -Wall -Wextra
STRIP          = $(CROSS_COMPILE)strip
X86_64_STRIP  ?= strip

all: fixgpt fixgpt-x86_64

fixgpt: fixgpt.c
	$(CC) $(CFLAGS) -o $@ $<
	$(STRIP) $@

fixgpt-x86_64: fixgpt.c
	$(X86_64_CC) $(CFLAGS) -o $@ $<
	$(X86_64_STRIP) $@

clean:
	rm -f fixgpt fixgpt-x86_64

.PHONY: all native x86_64 clean
