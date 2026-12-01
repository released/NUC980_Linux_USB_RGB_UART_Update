#include "hidraw_transport.h"

#include <errno.h>
#include <fcntl.h>
#include <linux/hidraw.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include "rgb_protocol.h"

static void RGB_HidSetError(char *error_text, size_t error_text_size,
                            const char *operation, const char *detail)
{
    if ((error_text != NULL) && (error_text_size != 0u))
        snprintf(error_text, error_text_size, "%s: %s", operation, detail);
}

static int RGB_HidOpenPath(RGB_HID_DEVICE_T *device, const char *path,
                           int require_identity, char *error_text,
                           size_t error_text_size)
{
    struct hidraw_devinfo info;
    int fd;

    fd = open(path, O_RDWR | O_NONBLOCK);
    if (fd < 0)
        return -1;
    memset(&info, 0, sizeof(info));
    if (ioctl(fd, HIDIOCGRAWINFO, &info) < 0)
    {
        RGB_HidSetError(error_text, error_text_size, "HIDIOCGRAWINFO", strerror(errno));
        close(fd);
        return -1;
    }
    if (require_identity &&
        ((info.vendor != RGB_USB_VID) || (info.product != RGB_USB_PID)))
    {
        close(fd);
        errno = ENODEV;
        return -1;
    }
    device->fd = fd;
    snprintf(device->path, sizeof(device->path), "%s", path);
    return 0;
}

int RGB_HidOpen(RGB_HID_DEVICE_T *device, const char *requested_path,
                char *error_text, size_t error_text_size)
{
    char path[64];
    int index;
    int permission_denied;

    if (device == NULL)
        return -1;
    memset(device, 0, sizeof(*device));
    device->fd = -1;
    if (requested_path != NULL)
    {
        if (RGB_HidOpenPath(device, requested_path, 1, error_text, error_text_size) == 0)
            return 0;
        if ((error_text != NULL) && (error_text_size != 0u) && (*error_text == '\0'))
            RGB_HidSetError(error_text, error_text_size, "open HID device", strerror(errno));
        return -1;
    }

    permission_denied = 0;
    for (index = 0; index < 256; index++)
    {
        snprintf(path, sizeof(path), "/dev/hidraw%d", index);
        if (RGB_HidOpenPath(device, path, 1, NULL, 0u) == 0)
            return 0;
        if (errno == EACCES)
            permission_denied = 1;
    }
    if (permission_denied)
        RGB_HidSetError(error_text, error_text_size, "open HID device",
                        "permission denied; check the hidraw device rule");
    else
        RGB_HidSetError(error_text, error_text_size, "open HID device",
                        "M032 VID 0416 PID 0125 was not found");
    return -1;
}

void RGB_HidClose(RGB_HID_DEVICE_T *device)
{
    if ((device != NULL) && (device->fd >= 0))
    {
        close(device->fd);
        device->fd = -1;
    }
}

int RGB_HidWrite(RGB_HID_DEVICE_T *device, const uint8_t *protocol_report,
                 int timeout_ms, char *error_text, size_t error_text_size)
{
    struct pollfd descriptor;
    uint8_t hid_report[RGB_HID_REPORT_SIZE];
    ssize_t written;
    int poll_result;

    if ((device == NULL) || (device->fd < 0) || (protocol_report == NULL))
        return -1;
    hid_report[0] = 0u;
    memcpy(&hid_report[1], protocol_report, RGB_REPORT_SIZE);
    descriptor.fd = device->fd;
    descriptor.events = POLLOUT;
    descriptor.revents = 0;
    do
    {
        poll_result = poll(&descriptor, 1u, timeout_ms);
    } while ((poll_result < 0) && (errno == EINTR));
    if (poll_result <= 0)
    {
        RGB_HidSetError(error_text, error_text_size, "wait for HID output",
                        (poll_result == 0) ? "timeout" : strerror(errno));
        return -1;
    }
    written = write(device->fd, hid_report, sizeof(hid_report));
    if (written != (ssize_t)sizeof(hid_report))
    {
        RGB_HidSetError(error_text, error_text_size, "write HID report",
                        (written < 0) ? strerror(errno) : "short write");
        return -1;
    }
    return 0;
}

int RGB_HidRead(RGB_HID_DEVICE_T *device, uint8_t *protocol_report,
                int timeout_ms, char *error_text, size_t error_text_size)
{
    struct pollfd descriptor;
    uint8_t buffer[RGB_HID_REPORT_SIZE];
    ssize_t length;
    int poll_result;

    if ((device == NULL) || (device->fd < 0) || (protocol_report == NULL))
        return -1;
    descriptor.fd = device->fd;
    descriptor.events = POLLIN;
    descriptor.revents = 0;
    do
    {
        poll_result = poll(&descriptor, 1u, timeout_ms);
    } while ((poll_result < 0) && (errno == EINTR));
    if (poll_result <= 0)
    {
        RGB_HidSetError(error_text, error_text_size, "wait for HID input",
                        (poll_result == 0) ? "timeout" : strerror(errno));
        return -1;
    }
    length = read(device->fd, buffer, sizeof(buffer));
    if (length == (ssize_t)RGB_REPORT_SIZE)
        memcpy(protocol_report, buffer, RGB_REPORT_SIZE);
    else if ((length == (ssize_t)RGB_HID_REPORT_SIZE) && (buffer[0] == 0u))
        memcpy(protocol_report, &buffer[1], RGB_REPORT_SIZE);
    else
    {
        RGB_HidSetError(error_text, error_text_size, "read HID report",
                        (length < 0) ? strerror(errno) : "unexpected report length");
        return -1;
    }
    return 0;
}
