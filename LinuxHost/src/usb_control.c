#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <time.h>
#endif

#include "rgb_protocol.h"
#include "usb_session.h"

typedef struct {
    RGB_USB_PROFILE profile;
    int off;
    unsigned char count, order, effect, red, green, blue;
    unsigned char speed, brightness, direction;
} RGB_USB_COMMAND;

static void usage(void)
{
    puts("Usage:\n"
         "  m032_rgb_usb custom|vendor check\n"
         "  m032_rgb_usb custom|vendor static COUNT grb|rgb R G B BRIGHTNESS\n"
         "  m032_rgb_usb custom|vendor effect COUNT grb|rgb EFFECT R G B SPEED BRIGHTNESS DIRECTION\n"
         "  m032_rgb_usb custom|vendor off\n"
         "COUNT=1..10, RGB/BRIGHTNESS=0..255, SPEED=1..255, DIRECTION=0..1.\n"
         "Custom effects: 0 Static, 1 Breathing, 2 Blink, 3 Gradient, 4 Flow.\n"
         "Vendor modes: 0 Off, 1 Static, 2 Breathing, 3 Strobe, 4 Cycling,\n"
         "  5 Random, 6 Music, 7 Wave, 8 Spring, 9 Water, 10 Rainbow.\n"
         "Vendor commands target stripe 1 (PA.0) and persist settings in MCU Flash.\n"
         "check reads descriptors only. No automatic command retries.");
}

static int byte_value(const char *text, unsigned int minimum,
                      unsigned int maximum, unsigned char *value)
{
    char *end;
    unsigned long parsed;
    const char *cursor;

    if (text == NULL || *text == '\0') return -1;
    for (cursor = text; *cursor != '\0'; ++cursor) {
        if (*cursor < '0' || *cursor > '9') return -1;
    }
    errno = 0;
    parsed = strtoul(text, &end, 10);
    if (errno != 0 || *end != '\0' || parsed < minimum || parsed > maximum) return -1;
    *value = (unsigned char)parsed;
    return 0;
}

static int send_report(libusb_device_handle *handle, unsigned char *report, int length)
{
    int transferred;
    int rc;
    int index;

    printf("USB OUT 02 (%d bytes):", length);
    for (index = 0; index < (length < 12 ? length : 12); ++index) printf(" %02x", report[index]);
    putchar('\n');
    transferred = 0;
    rc = libusb_interrupt_transfer(handle, 0x02, report, length, &transferred, 2000);
    if (rc < 0 || transferred != length) {
        fprintf(stderr, "USB OUT result=%s (%d), transferred=%d/%d. "
                "Device execution may be partial/unknown; not retried.\n",
                libusb_error_name(rc), rc, transferred, length);
        return 1;
    }
    return 0;
}

static int send_custom_report(libusb_device_handle *handle, unsigned char *report)
{
#ifndef _WIN32
    struct timespec remaining;
#endif

    if (send_report(handle, report, RGB_REPORT_SIZE) != 0) return 1;
    /* The published firmware has one pending OUT buffer and no command ACK.
     * Leave foreground processing/UART logging time after each report, including
     * the last report before another CLI invocation. This is pacing, not an ACK. */
#ifdef _WIN32
    Sleep(100);
#else
    remaining.tv_sec = 0;
    remaining.tv_nsec = 100000000L;
    while (nanosleep(&remaining, &remaining) != 0) {
        if (errno != EINTR) {
            fprintf(stderr, "Command pacing failed; device execution is unknown. No retry.\n");
            return 1;
        }
    }
#endif
    return 0;
}

static int custom_command(libusb_device_handle *handle, const RGB_USB_COMMAND *command)
{
    unsigned char report[RGB_REPORT_SIZE];
    unsigned char payload[7];
    unsigned char sequence;

    sequence = 0;
    if (command->off) {
        if (RGB_ProtocolBuild(report, sequence, RGB_CMD_STOP, NULL, 0) != 0) return 1;
    } else {
        payload[0] = command->count;
        payload[1] = command->order;
        payload[2] = command->brightness;
        if (RGB_ProtocolBuild(report, sequence++, RGB_CMD_SET_CONFIG, payload, 3) != 0) return 1;
        if (send_custom_report(handle, report) != 0) return 1;
        payload[0] = command->effect;
        payload[1] = command->red;
        payload[2] = command->green;
        payload[3] = command->blue;
        payload[4] = command->speed;
        payload[5] = command->brightness;
        payload[6] = command->direction;
        if (RGB_ProtocolBuild(report, sequence, RGB_CMD_SET_EFFECT, payload, 7) != 0) return 1;
    }
    return send_custom_report(handle, report);
}

static int vendor_command(libusb_device_handle *handle, const RGB_USB_COMMAND *command)
{
    unsigned char report[8];

    puts("Vendor SET_STRIPE/SET_MODE persist MCU Flash; one command sequence only.");
    if (!command->off) {
        memset(report, 0, sizeof(report));
        report[0] = 0x02; /* Report ID: SET_STRIPE. */
        report[1] = 0x01; /* Stripe 1: PA.0. */
        report[2] = command->count;
        report[3] = command->order;
        report[4] = command->direction;
        report[5] = 0; /* Disable AP Sync for built-in effects. */
        if (send_report(handle, report, (int)sizeof(report)) != 0) return 1;
    }
    report[0] = 0x03; /* Report ID: SET_MODE. */
    report[1] = 0x01;
    report[2] = (unsigned char)(0x10u + command->effect);
    report[3] = command->red;
    report[4] = command->green;
    report[5] = command->blue;
    report[6] = command->brightness;
    report[7] = command->speed;
    return send_report(handle, report, (int)sizeof(report));
}

static int control_action(libusb_device_handle *handle, void *argument)
{
    const RGB_USB_COMMAND *command;
    int rc;

    command = (const RGB_USB_COMMAND *)argument;
    rc = command->profile == RGB_USB_CUSTOM ? custom_command(handle, command) : vendor_command(handle, command);
    if (rc == 0) puts("USB OUT completed. Confirm MCU UART/LED response; these commands have no application ACK.");
    return rc;
}

int rgb_usb_control_run(int argc, char **argv)
{
    RGB_USB_COMMAND command;
    int rgb_index;
    int brightness_index;
    unsigned int effect_limit;

    if (argc == 2 && strcmp(argv[1], "--help") == 0) {
        usage();
        return 0;
    }
    memset(&command, 0, sizeof(command));
    command.speed = 128;
    if (argc < 3) goto invalid;
    if (strcmp(argv[1], "custom") == 0) command.profile = RGB_USB_CUSTOM;
    else if (strcmp(argv[1], "vendor") == 0) command.profile = RGB_USB_VENDOR;
    else goto invalid;
    if (argc == 3 && strcmp(argv[2], "check") == 0)
        return RGB_USB_SessionRun(command.profile, NULL, NULL);
    if (argc == 3 && strcmp(argv[2], "off") == 0) {
        command.off = 1;
        return RGB_USB_SessionRun(command.profile, control_action, &command);
    }
    if (argc == 9 && strcmp(argv[2], "static") == 0) {
        command.effect = command.profile == RGB_USB_CUSTOM ? 0 : 1;
        rgb_index = 5;
        brightness_index = 8;
    } else if (argc == 12 && strcmp(argv[2], "effect") == 0) {
        effect_limit = command.profile == RGB_USB_CUSTOM ? 4u : 10u;
        if (byte_value(argv[5], 0, effect_limit, &command.effect) != 0 ||
            byte_value(argv[9], 1, 255, &command.speed) != 0 ||
            byte_value(argv[11], 0, 1, &command.direction) != 0) goto invalid;
        rgb_index = 6;
        brightness_index = 10;
    } else goto invalid;
    if (byte_value(argv[3], 1, RGB_MAX_LED_COUNT, &command.count) != 0) goto invalid;
    if (strcmp(argv[4], "grb") == 0) command.order = RGB_ORDER_GRB;
    else if (strcmp(argv[4], "rgb") == 0) command.order = RGB_ORDER_RGB;
    else goto invalid;
    if (byte_value(argv[rgb_index], 0, 255, &command.red) != 0 ||
        byte_value(argv[rgb_index + 1], 0, 255, &command.green) != 0 ||
        byte_value(argv[rgb_index + 2], 0, 255, &command.blue) != 0 ||
        byte_value(argv[brightness_index], 0, 255, &command.brightness) != 0) goto invalid;
    return RGB_USB_SessionRun(command.profile, control_action, &command);
invalid:
    usage();
    return 2;
}

#ifndef RGB_USB_CONTROL_NO_MAIN
int main(int argc, char **argv)
{
    return rgb_usb_control_run(argc, argv);
}
#endif
