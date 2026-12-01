CROSS_COMPILE ?=
CC := $(CROSS_COMPILE)gcc
HOSTCC ?= gcc
PKG_CONFIG ?= pkg-config
CFLAGS ?= -O2 -std=c99 -Wall -Wextra -Werror
CPPFLAGS ?= -Isrc -D_POSIX_C_SOURCE=200809L

TARGET := m032_rgb_host
SOURCES := src/main.c src/hidraw_transport.c src/rgb_protocol.c src/rgb_pattern.c
TEST_PROTOCOL := build/test_protocol
TEST_PATTERN := build/test_pattern
PROBE := m032_usb_probe
USB_CONTROL := m032_rgb_usb
TEST_PROBE := build/test_usb_probe
TEST_USB_CONTROL := build/test_usb_control
USB_CFLAGS = $(shell $(PKG_CONFIG) --cflags libusb-1.0)
USB_LIBS = $(shell $(PKG_CONFIG) --libs libusb-1.0)

.PHONY: all clean test probe test-probe usb test-usb

all: $(TARGET)

$(TARGET): $(SOURCES)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $(SOURCES)

probe: $(PROBE)

$(PROBE): src/usb_probe.c src/usb_session.h
	$(PKG_CONFIG) --exists libusb-1.0
	$(CC) $(CPPFLAGS) $(CFLAGS) $(USB_CFLAGS) -o $@ $< $(USB_LIBS)

usb: $(USB_CONTROL)

$(USB_CONTROL): src/usb_control.c src/usb_probe.c src/usb_session.h src/rgb_protocol.c src/rgb_protocol.h
	$(PKG_CONFIG) --exists libusb-1.0
	$(CC) $(CPPFLAGS) $(CFLAGS) $(USB_CFLAGS) -DRGB_USB_PROBE_NO_MAIN -o $@ src/usb_control.c src/usb_probe.c src/rgb_protocol.c $(USB_LIBS)

$(TEST_PROBE): build tests/test_usb_probe.c src/usb_probe.c
	$(PKG_CONFIG) --exists libusb-1.0
	$(HOSTCC) $(CPPFLAGS) $(CFLAGS) $(USB_CFLAGS) -DRGB_USB_PROBE_NO_MAIN -o $@ tests/test_usb_probe.c src/usb_probe.c

test-probe: $(TEST_PROBE)
	./$(TEST_PROBE)

$(TEST_USB_CONTROL): build tests/test_usb_control.c tests/test_usb_probe.c src/usb_control.c src/usb_probe.c src/usb_session.h src/rgb_protocol.c src/rgb_protocol.h
	$(PKG_CONFIG) --exists libusb-1.0
	$(HOSTCC) $(CPPFLAGS) $(CFLAGS) $(USB_CFLAGS) -DRGB_USB_PROBE_NO_MAIN -DRGB_USB_CONTROL_NO_MAIN -o $@ tests/test_usb_control.c src/usb_control.c src/usb_probe.c src/rgb_protocol.c

test-usb: test-probe $(TEST_USB_CONTROL)
	./$(TEST_USB_CONTROL)

build:
	mkdir -p build

$(TEST_PROTOCOL): build tests/test_protocol.c src/rgb_protocol.c
	$(HOSTCC) $(CPPFLAGS) $(CFLAGS) -o $@ tests/test_protocol.c src/rgb_protocol.c

$(TEST_PATTERN): build tests/test_pattern.c src/rgb_pattern.c
	$(HOSTCC) $(CPPFLAGS) $(CFLAGS) -o $@ tests/test_pattern.c src/rgb_pattern.c

test: $(TEST_PROTOCOL) $(TEST_PATTERN)
	./$(TEST_PROTOCOL)
	./$(TEST_PATTERN)

clean:
	rm -f $(TARGET) $(TEST_PROTOCOL) $(TEST_PATTERN) $(PROBE) $(TEST_PROBE)
	rmdir build 2>/dev/null || true
