CROSS_COMPILE ?= aarch64-linux-gnu-
CC             = $(CROSS_COMPILE)gcc
CFLAGS        ?= -static -O2 -Wall -Wextra
STRIP          = $(CROSS_COMPILE)strip

all: fixgpt

fixgpt: fixgpt.c
	$(CC) $(CFLAGS) -o $@ $<
	$(STRIP) $@

clean:
	rm -f fixgpt

.PHONY: all native clean
