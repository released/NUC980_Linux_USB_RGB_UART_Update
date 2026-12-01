CROSS_COMPILE ?=
CC := $(CROSS_COMPILE)gcc
CFLAGS ?= -O2 -std=c99 -Wall -Wextra -Werror
CPPFLAGS += -I../../shared
OUTPUT ?= nu_uart_updated
$(OUTPUT): main.c store.c store.h ../../shared/update_protocol.c ../../shared/sha256.c
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ main.c store.c ../../shared/update_protocol.c ../../shared/sha256.c
