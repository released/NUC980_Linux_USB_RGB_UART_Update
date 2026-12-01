#ifndef M032_USB_SESSION_H
#define M032_USB_SESSION_H

#include <libusb.h>

typedef enum {
    RGB_USB_CUSTOM,
    RGB_USB_VENDOR
} RGB_USB_PROFILE;

typedef int (*RGB_USB_ACTION)(libusb_device_handle *handle, void *argument);

/* Validate the selected wire contract before running an optional action. */
int RGB_USB_SessionRun(RGB_USB_PROFILE profile, RGB_USB_ACTION action, void *argument);

#endif
