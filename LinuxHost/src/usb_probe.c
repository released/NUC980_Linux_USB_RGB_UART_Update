#include <stdio.h>
#include <string.h>
#include <libusb.h>
#include "usb_session.h"

#define PROBE_VID 0x0416u
#define PROBE_PID 0x0125u
#define PROBE_INTERFACE 0
#define PROBE_REPORT_LIMIT 512u

static const unsigned char expected_report[] = {
    0x06, 0x00, 0xff, 0x09, 0x01, 0xa1, 0x01,
    0x15, 0x00, 0x26, 0xff, 0x00, 0x75, 0x08,
    0x95, 0x40, 0x09, 0x01, 0x81, 0x02,
    0x95, 0x40, 0x09, 0x01, 0x91, 0x02, 0xc0
};

/* EC_M032_SPI_WS2812B_LED_Strip_V1.00 report descriptor wire bytes. */
static const unsigned char vendor_report[] = {
    0x05, 0x01, 0x09, 0x00, 0xa1, 0x01, 0x85, 0x01, 0x15, 0x00, 0x25, 0xff, 0x19, 0x01,
    0x29, 0x08, 0x95, 0x07, 0x75, 0x08, 0x81, 0x02, 0x19, 0x01, 0x29, 0x08, 0x91, 0x02,
    0x85, 0x02, 0x15, 0x00, 0x25, 0xff, 0x95, 0x07, 0x75, 0x08, 0x19, 0x01, 0x29, 0x08,
    0x91, 0x02, 0x85, 0x03, 0x15, 0x00, 0x25, 0xff, 0x95, 0x07, 0x75, 0x08, 0x19, 0x01,
    0x29, 0x08, 0x91, 0x02, 0x06, 0x00, 0xff, 0x09, 0x01, 0xa1, 0x01, 0x85, 0x04, 0x09,
    0x01, 0x15, 0x00, 0x25, 0xff, 0x75, 0x08, 0x96, 0x2d, 0x01, 0xb1, 0x02, 0xc0, 0xc0
};

static void usb_error(const char *operation, int code)
{
    fprintf(stderr, "%s: %s (%d)\n", operation,
            libusb_error_name(code), code);
}

static int report_length(const struct libusb_interface_descriptor *alt)
{
    const unsigned char *data;
    int left;
    int size;
    int index;
    int length;

    data = alt->extra;
    left = alt->extra_length;
    length = -1;
    while (left > 0) {
        if (data == NULL || left < 2 || data[0] < 2 || data[0] > left) {
            return -1;
        }
        size = data[0];
        if (data[1] == 0x21) {
            if (size < 6 || 6 + 3 * data[5] > size) {
                return -1;
            }
            for (index = 6; index < 6 + 3 * data[5]; index += 3) {
                if (data[index] == 0x22) {
                    if (length != -1) {
                        return -1;
                    }
                    length = data[index + 1] | (data[index + 2] << 8);
                }
            }
        }
        data += size;
        left -= size;
    }
    return length;
}

static int check_configuration(const struct libusb_config_descriptor *config)
{
    const struct libusb_interface_descriptor *alt;
    const struct libusb_endpoint_descriptor *ep;
    unsigned int seen;
    int index;
    int length;

    if (config->bConfigurationValue != 1 || config->bNumInterfaces != 1 ||
        config->interface[0].num_altsetting != 1) {
        return -1;
    }
    alt = &config->interface[0].altsetting[0];
    if (alt->bInterfaceNumber != PROBE_INTERFACE || alt->bAlternateSetting != 0 ||
        alt->bInterfaceClass != LIBUSB_CLASS_HID || alt->bInterfaceSubClass != 0 ||
        alt->bInterfaceProtocol != 0 || alt->bNumEndpoints != 2) {
        return -1;
    }
    seen = 0;
    for (index = 0; index < alt->bNumEndpoints; ++index) {
        ep = &alt->endpoint[index];
        if (ep->bmAttributes != LIBUSB_TRANSFER_TYPE_INTERRUPT ||
            ep->wMaxPacketSize != 64 || ep->bInterval != 1) {
            return -1;
        }
        if (ep->bEndpointAddress == 0x81) {
            seen |= 1u;
        } else if (ep->bEndpointAddress == 0x02) {
            seen |= 2u;
        } else {
            return -1;
        }
    }
    length = report_length(alt);
    if (seen != 3u || length <= 0 || length > (int)PROBE_REPORT_LIMIT) {
        return -1;
    }
    return length;
}

int RGB_USB_SessionRun(RGB_USB_PROFILE profile, RGB_USB_ACTION action, void *argument)
{
    libusb_context *context;
    libusb_device **devices;
    libusb_device *selected;
    libusb_device_handle *handle;
    struct libusb_device_descriptor descriptor;
    struct libusb_config_descriptor *config;
    unsigned char report[PROBE_REPORT_LIMIT];
    ssize_t count;
    ssize_t index;
    int candidates;
    int declared_length;
    int rc;
    int length;
    int result;
    int claimed;
    int detached;
    const unsigned char *expected;
    size_t expected_length;

    if (profile != RGB_USB_CUSTOM && profile != RGB_USB_VENDOR) {
        return 2;
    }
    expected = profile == RGB_USB_CUSTOM ? expected_report : vendor_report;
    expected_length = profile == RGB_USB_CUSTOM ? sizeof(expected_report) : sizeof(vendor_report);

    context = NULL;
    devices = NULL;
    selected = NULL;
    handle = NULL;
    config = NULL;
    result = 1;
    claimed = 0;
    detached = 0;
    candidates = 0;
    rc = libusb_init(&context);
    if (rc < 0) {
        usb_error("libusb_init", rc);
        return 1;
    }
    count = libusb_get_device_list(context, &devices);
    if (count < 0) {
        usb_error("get_device_list", (int)count);
        goto cleanup;
    }
    for (index = 0; index < count; ++index) {
        rc = libusb_get_device_descriptor(devices[index], &descriptor);
        if (rc < 0) {
            usb_error("get_device_descriptor", rc);
            goto cleanup;
        }
        if (descriptor.idVendor == PROBE_VID && descriptor.idProduct == PROBE_PID) {
            selected = devices[index];
            ++candidates;
        }
    }
    if (candidates != 1) {
        fprintf(stderr, "Expected exactly one 0416:0125 device; found %d.\n", candidates);
        goto cleanup;
    }
    printf("Device 0416:0125 bus=%03u address=%03u speed_code=%d\n",
           (unsigned int)libusb_get_bus_number(selected),
           (unsigned int)libusb_get_device_address(selected),
           libusb_get_device_speed(selected));
    rc = libusb_get_active_config_descriptor(selected, &config);
    if (rc < 0) {
        usb_error("get_active_config_descriptor", rc);
        goto cleanup;
    }
    declared_length = check_configuration(config);
    if (declared_length < 0) {
        fprintf(stderr, "Configuration/interface/endpoint/HID descriptor contract mismatch.\n");
        goto cleanup;
    }
    printf("Configuration=1 interface=0 alt=0 HID IN=81 OUT=02 maxpacket=64; report length=%d\n",
           declared_length);
    rc = libusb_open(selected, &handle);
    if (rc < 0) {
        usb_error("libusb_open", rc);
        goto cleanup;
    }
    rc = libusb_kernel_driver_active(handle, PROBE_INTERFACE);
    if (rc < 0) {
        usb_error("kernel_driver_active", rc);
        goto cleanup;
    }
    printf("Kernel driver active=%d\n", rc);
    /* Track only detachment performed by this process, including claim failures. */
    if (rc == 1) {
        rc = libusb_detach_kernel_driver(handle, PROBE_INTERFACE);
        if (rc < 0) {
            usb_error("detach_kernel_driver", rc);
            goto cleanup;
        }
        detached = 1;
        puts("Kernel driver detached for this session.");
    }
    rc = libusb_claim_interface(handle, PROBE_INTERFACE);
    if (rc < 0) {
        usb_error("claim_interface", rc);
        goto cleanup;
    }
    claimed = 1;
    /* Standard interface GET_DESCRIPTOR, HID Report type 0x22; no LED commands. */
    length = libusb_control_transfer(handle, 0x81, LIBUSB_REQUEST_GET_DESCRIPTOR,
                                    0x2200, PROBE_INTERFACE, report,
                                    (uint16_t)declared_length, 2000);
    if (length < 0) {
        usb_error("GET_DESCRIPTOR(report)", length);
        goto cleanup;
    }
    printf("Report descriptor: %d bytes\n", length);
    for (rc = 0; rc < length; ++rc) {
        printf("%02x%s", report[rc], (rc + 1) % 16 == 0 ? "\n" : " ");
    }
    if (length % 16 != 0) {
        putchar('\n');
    }
    if (length != declared_length || length != (int)expected_length ||
        memcmp(report, expected, expected_length) != 0) {
        fprintf(stderr, "Selected %s report descriptor mismatch or short read; no LED command sent.\n",
                profile == RGB_USB_CUSTOM ? "custom" : "vendor");
        goto cleanup;
    }
    puts(profile == RGB_USB_CUSTOM ?
         "Custom RGB descriptor matched (64-byte Input/Output, no Report ID)." :
         "Vendor LED descriptor matched (8-byte Output reports with Report IDs).");
    result = action == NULL ? 0 : action(handle, argument);

cleanup:
    if (claimed) {
        rc = libusb_release_interface(handle, PROBE_INTERFACE);
        if (rc < 0) {
            usb_error("release_interface", rc);
            result = 1;
        }
    }
    if (detached) {
        rc = libusb_attach_kernel_driver(handle, PROBE_INTERFACE);
        if (rc < 0) {
            usb_error("restore_kernel_driver", rc);
            result = 1;
        } else {
            puts("Kernel driver reattached.");
        }
    }
    if (handle != NULL) {
        libusb_close(handle);
    }
    if (config != NULL) {
        libusb_free_config_descriptor(config);
    }
    if (devices != NULL) {
        libusb_free_device_list(devices, 1);
    }
    libusb_exit(context);
    if (result == 0) {
        puts("USB session OK: selected contract matched and resources released.");
    }
    return result;
}

int rgb_usb_probe_run(void)
{
    return RGB_USB_SessionRun(RGB_USB_CUSTOM, NULL, NULL);
}

#ifndef RGB_USB_PROBE_NO_MAIN
int main(int argc, char **argv)
{
    if (argc == 2 && strcmp(argv[1], "--help") == 0) {
        puts("Usage: m032_usb_probe\nReads one custom M032 RGB HID device; sends no LED commands.");
        return 0;
    }
    if (argc != 1) {
        fprintf(stderr, "Usage: m032_usb_probe\n");
        return 2;
    }
    return rgb_usb_probe_run();
}
#endif
