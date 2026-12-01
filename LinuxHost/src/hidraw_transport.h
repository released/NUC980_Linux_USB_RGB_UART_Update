#ifndef M032_HIDRAW_TRANSPORT_H
#define M032_HIDRAW_TRANSPORT_H

#include <stddef.h>
#include <stdint.h>

typedef struct
{
    int fd;
    char path[64];
} RGB_HID_DEVICE_T;

int RGB_HidOpen(RGB_HID_DEVICE_T *device, const char *requested_path,
                char *error_text, size_t error_text_size);
void RGB_HidClose(RGB_HID_DEVICE_T *device);
int RGB_HidWrite(RGB_HID_DEVICE_T *device, const uint8_t *protocol_report,
                 int timeout_ms, char *error_text, size_t error_text_size);
int RGB_HidRead(RGB_HID_DEVICE_T *device, uint8_t *protocol_report,
                int timeout_ms, char *error_text, size_t error_text_size);

#endif
