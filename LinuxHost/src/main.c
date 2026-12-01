#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "hidraw_transport.h"
#include "rgb_pattern.h"
#include "rgb_protocol.h"

static volatile sig_atomic_t s_stop_requested;
static uint8_t s_sequence;

static void RGB_OnSignal(int signal_number)
{
    (void)signal_number;
    s_stop_requested = 1;
}

static void RGB_PrintUsage(const char *program)
{
    fprintf(stderr,
            "Usage:\n"
            "  %s [--device /dev/hidrawN] info\n"
            "  %s [--device /dev/hidrawN] config COUNT grb|rgb BRIGHTNESS\n"
            "  %s [--device /dev/hidrawN] static R G B\n"
            "  %s [--device /dev/hidrawN] effect EFFECT R G B SPEED BRIGHTNESS DIRECTION\n"
            "  %s [--device /dev/hidrawN] stop\n"
            "  %s [--device /dev/hidrawN] play FILE [--loop] [--order grb|rgb] [--brightness N]\n",
            program, program, program, program, program, program);
}

static int RGB_ParseByte(const char *text, uint8_t minimum, uint8_t maximum,
                         uint8_t *value)
{
    char *end;
    unsigned long parsed;

    errno = 0;
    parsed = strtoul(text, &end, 0);
    if ((errno != 0) || (end == text) || (*end != '\0') ||
        (parsed < minimum) || (parsed > maximum))
        return -1;
    *value = (uint8_t)parsed;
    return 0;
}

static int RGB_Send(RGB_HID_DEVICE_T *device, uint8_t command,
                    const uint8_t *payload, size_t payload_length)
{
    uint8_t report[RGB_REPORT_SIZE];
    char error_text[160];

    error_text[0] = '\0';
    if (RGB_ProtocolBuild(report, s_sequence++, command, payload, payload_length) != 0)
    {
        fprintf(stderr, "Cannot build command 0x%02X.\n", command);
        return -1;
    }
    if (RGB_HidWrite(device, report, 1000, error_text, sizeof(error_text)) != 0)
    {
        fprintf(stderr, "%s\n", error_text);
        return -1;
    }
    return 0;
}

static int RGB_SendConfig(RGB_HID_DEVICE_T *device, uint8_t count,
                          uint8_t order, uint8_t brightness)
{
    uint8_t payload[3];

    payload[0] = count;
    payload[1] = order;
    payload[2] = brightness;
    return RGB_Send(device, RGB_CMD_SET_CONFIG, payload, sizeof(payload));
}

static int RGB_SendPixels(RGB_HID_DEVICE_T *device, const RGB_PATTERN_T *pattern,
                          const RGB_PATTERN_FRAME_T *frame)
{
    uint8_t payload[1u + RGB_MAX_LED_COUNT * 3u];
    size_t pixel_bytes;

    pixel_bytes = (size_t)pattern->led_count * 3u;
    payload[0] = pattern->led_count;
    memcpy(&payload[1], frame->pixels, pixel_bytes);
    return RGB_Send(device, RGB_CMD_SET_PIXELS, payload, pixel_bytes + 1u);
}

static void RGB_AddMilliseconds(struct timespec *time_value, uint16_t milliseconds)
{
    time_value->tv_sec += milliseconds / 1000u;
    time_value->tv_nsec += (long)(milliseconds % 1000u) * 1000000L;
    if (time_value->tv_nsec >= 1000000000L)
    {
        time_value->tv_sec++;
        time_value->tv_nsec -= 1000000000L;
    }
}

static int RGB_SleepUntil(const struct timespec *deadline)
{
    int result;

    do
    {
        result = clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, deadline, NULL);
    } while ((result == EINTR) && !s_stop_requested);
    return (result == 0) || s_stop_requested ? 0 : -1;
}

static int RGB_PlayPattern(RGB_HID_DEVICE_T *device, const char *path,
                           int loop, uint8_t order, uint8_t brightness)
{
    RGB_PATTERN_T pattern;
    struct timespec deadline;
    char error_text[160];
    size_t frame_index;
    int result;

    error_text[0] = '\0';
    if (RGB_PatternLoad(path, &pattern, error_text, sizeof(error_text)) != 0)
    {
        fprintf(stderr, "%s: %s\n", path, error_text);
        return -1;
    }
    result = -1;
    if (RGB_SendConfig(device, pattern.led_count, order, brightness) != 0)
        goto done;
    if (clock_gettime(CLOCK_MONOTONIC, &deadline) != 0)
    {
        fprintf(stderr, "clock_gettime: %s\n", strerror(errno));
        goto done;
    }
    do
    {
        for (frame_index = 0u;
             (frame_index < pattern.frame_count) && !s_stop_requested;
             frame_index++)
        {
            if (RGB_SendPixels(device, &pattern, &pattern.frames[frame_index]) != 0)
                goto done;
            RGB_AddMilliseconds(&deadline, pattern.frames[frame_index].duration_ms);
            if (RGB_SleepUntil(&deadline) != 0)
            {
                fprintf(stderr, "clock_nanosleep failed\n");
                goto done;
            }
        }
    } while (loop && !s_stop_requested);
    result = 0;

done:
    RGB_PatternFree(&pattern);
    return result;
}

static int RGB_CommandInfo(RGB_HID_DEVICE_T *device)
{
    uint8_t report[RGB_REPORT_SIZE];
    uint8_t expected_sequence;
    char error_text[160];

    expected_sequence = s_sequence;
    if (RGB_Send(device, RGB_CMD_GET_INFO, NULL, 0u) != 0)
        return -1;
    error_text[0] = '\0';
    if (RGB_HidRead(device, report, 1000, error_text, sizeof(error_text)) != 0)
    {
        fprintf(stderr, "%s\n", error_text);
        return -1;
    }
    if (!RGB_ProtocolValidate(report) || (report[2] != RGB_RSP_INFO) ||
        (report[3] != expected_sequence) || (report[4] != 6u))
    {
        fprintf(stderr, "Invalid GET_INFO response.\n");
        return -1;
    }
    printf("Device: %s\n", device->path);
    printf("Firmware: %u.%u\n", report[6], report[7]);
    printf("Protocol: %u\n", report[1]);
    printf("Maximum LEDs: %u\n", report[8]);
    printf("RX queue capacity: %u\n", report[9]);
    printf("Capabilities: 0x%02X\n", report[10]);
    return report[5] == 0u ? 0 : -1;
}

int main(int argc, char **argv)
{
    RGB_HID_DEVICE_T device;
    const char *device_path;
    const char *command;
    char error_text[160];
    uint8_t values[8];
    uint8_t order;
    uint8_t brightness;
    int argument;
    int loop;
    int result;

    device_path = NULL;
    argument = 1;
    if ((argument + 1 < argc) && (strcmp(argv[argument], "--device") == 0))
    {
        device_path = argv[argument + 1];
        argument += 2;
    }
    if (argument >= argc)
    {
        RGB_PrintUsage(argv[0]);
        return 2;
    }
    command = argv[argument++];
    error_text[0] = '\0';
    if (RGB_HidOpen(&device, device_path, error_text, sizeof(error_text)) != 0)
    {
        fprintf(stderr, "%s\n", error_text);
        return 1;
    }
    signal(SIGINT, RGB_OnSignal);
    signal(SIGTERM, RGB_OnSignal);
    result = -1;

    if ((strcmp(command, "info") == 0) && (argument == argc))
    {
        result = RGB_CommandInfo(&device);
    }
    else if ((strcmp(command, "config") == 0) && (argument + 3 == argc) &&
             (RGB_ParseByte(argv[argument], 1u, RGB_MAX_LED_COUNT, &values[0]) == 0) &&
             (RGB_ParseByte(argv[argument + 2], 0u, 255u, &values[2]) == 0))
    {
        if (strcmp(argv[argument + 1], "grb") == 0)
            values[1] = RGB_ORDER_GRB;
        else if (strcmp(argv[argument + 1], "rgb") == 0)
            values[1] = RGB_ORDER_RGB;
        else
            goto usage;
        result = RGB_SendConfig(&device, values[0], values[1], values[2]);
    }
    else if ((strcmp(command, "static") == 0) && (argument + 3 == argc) &&
             (RGB_ParseByte(argv[argument], 0u, 255u, &values[0]) == 0) &&
             (RGB_ParseByte(argv[argument + 1], 0u, 255u, &values[1]) == 0) &&
             (RGB_ParseByte(argv[argument + 2], 0u, 255u, &values[2]) == 0))
    {
        result = RGB_Send(&device, RGB_CMD_SET_STATIC, values, 3u);
    }
    else if ((strcmp(command, "effect") == 0) && (argument + 7 == argc))
    {
        int index;

        for (index = 0; index < 7; index++)
        {
            if (RGB_ParseByte(argv[argument + index], 0u, 255u, &values[index]) != 0)
                goto usage;
        }
        if (values[0] > 4u)
            goto usage;
        result = RGB_Send(&device, RGB_CMD_SET_EFFECT, values, 7u);
    }
    else if ((strcmp(command, "stop") == 0) && (argument == argc))
    {
        result = RGB_Send(&device, RGB_CMD_STOP, NULL, 0u);
    }
    else if ((strcmp(command, "play") == 0) && (argument < argc))
    {
        const char *pattern_path;

        pattern_path = argv[argument++];
        loop = 0;
        order = RGB_ORDER_GRB;
        brightness = 255u;
        while (argument < argc)
        {
            if (strcmp(argv[argument], "--loop") == 0)
            {
                loop = 1;
                argument++;
            }
            else if ((argument + 1 < argc) && (strcmp(argv[argument], "--order") == 0))
            {
                if (strcmp(argv[argument + 1], "grb") == 0)
                    order = RGB_ORDER_GRB;
                else if (strcmp(argv[argument + 1], "rgb") == 0)
                    order = RGB_ORDER_RGB;
                else
                    goto usage;
                argument += 2;
            }
            else if ((argument + 1 < argc) && (strcmp(argv[argument], "--brightness") == 0) &&
                     (RGB_ParseByte(argv[argument + 1], 0u, 255u, &brightness) == 0))
            {
                argument += 2;
            }
            else
            {
                goto usage;
            }
        }
        result = RGB_PlayPattern(&device, pattern_path, loop, order, brightness);
        if (s_stop_requested)
            RGB_Send(&device, RGB_CMD_STOP, NULL, 0u);
    }
    else
    {
usage:
        RGB_PrintUsage(argv[0]);
        result = -2;
    }

    RGB_HidClose(&device);
    return result == 0 ? 0 : (result == -2 ? 2 : 1);
}
