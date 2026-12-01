#include "rgb_pattern.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RGB_PATTERN_LINE_SIZE 8192u

static void RGB_SetError(char *error_text, size_t error_text_size, const char *message)
{
    if ((error_text != NULL) && (error_text_size != 0u))
        snprintf(error_text, error_text_size, "%s", message);
}

static char *RGB_Trim(char *text)
{
    char *end;

    while ((*text != '\0') && isspace((unsigned char)*text))
        text++;
    end = text + strlen(text);
    while ((end > text) && isspace((unsigned char)end[-1]))
        end--;
    *end = '\0';
    return text;
}

static int RGB_ParseUnsigned(const char *text, unsigned long minimum,
                             unsigned long maximum, unsigned long *value)
{
    char *end;
    unsigned long parsed;

    errno = 0;
    parsed = strtoul(text, &end, 10);
    if ((errno != 0) || (end == text) || (*RGB_Trim(end) != '\0') ||
        (parsed < minimum) || (parsed > maximum))
        return -1;
    *value = parsed;
    return 0;
}

static int RGB_HexNibble(char value)
{
    if ((value >= '0') && (value <= '9'))
        return value - '0';
    value = (char)toupper((unsigned char)value);
    if ((value >= 'A') && (value <= 'F'))
        return value - 'A' + 10;
    return -1;
}

static int RGB_ParseColor(const char *text, uint8_t *rgb)
{
    size_t index;
    int high;
    int low;

    if (strlen(text) != 6u)
        return -1;
    for (index = 0u; index < 3u; index++)
    {
        high = RGB_HexNibble(text[index * 2u]);
        low = RGB_HexNibble(text[index * 2u + 1u]);
        if ((high < 0) || (low < 0))
            return -1;
        rgb[index] = (uint8_t)((high << 4) | low);
    }
    return 0;
}

static int RGB_AppendFrame(RGB_PATTERN_T *pattern, unsigned long duration_ms)
{
    RGB_PATTERN_FRAME_T *frames;

    if (pattern->frame_count >= RGB_PATTERN_MAX_FRAMES)
        return -1;
    frames = (RGB_PATTERN_FRAME_T *)realloc(
        pattern->frames, (pattern->frame_count + 1u) * sizeof(RGB_PATTERN_FRAME_T));
    if (frames == NULL)
        return -1;
    pattern->frames = frames;
    memset(&pattern->frames[pattern->frame_count], 0, sizeof(RGB_PATTERN_FRAME_T));
    pattern->frames[pattern->frame_count].duration_ms = (uint16_t)duration_ms;
    pattern->frame_count++;
    return 0;
}

static int RGB_ParseFrameLine(const char *line, size_t expected_index,
                              unsigned long *duration_ms)
{
    char extra;
    unsigned long frame_index;
    unsigned long duration;
    int fields;

    extra = '\0';
    fields = sscanf(line, "frame %lu duration=%lu %c", &frame_index, &duration, &extra);
    if ((fields != 2) || (frame_index != expected_index) ||
        (duration < 1u) || (duration > 60000u))
        return -1;
    *duration_ms = duration;
    return 0;
}

static int RGB_ParsePixels(char *text, RGB_PATTERN_T *pattern)
{
    char *token;
    size_t led;

    if ((pattern->frame_count == 0u) || (pattern->led_count == 0u))
        return -1;
    led = 0u;
    token = strtok(text, " \t");
    while (token != NULL)
    {
        if ((led >= pattern->led_count) ||
            (RGB_ParseColor(token,
                            &pattern->frames[pattern->frame_count - 1u].pixels[led * 3u]) != 0))
            return -1;
        led++;
        token = strtok(NULL, " \t");
    }
    return led == pattern->led_count ? 0 : -1;
}

int RGB_PatternLoad(const char *path, RGB_PATTERN_T *pattern,
                    char *error_text, size_t error_text_size)
{
    FILE *file;
    char line_buffer[RGB_PATTERN_LINE_SIZE];
    char *line;
    long file_size;
    unsigned long value;
    int saw_header;
    int saw_pixels;
    int result;

    if ((path == NULL) || (pattern == NULL))
        return -1;
    memset(pattern, 0, sizeof(*pattern));
    file = fopen(path, "rb");
    if (file == NULL)
    {
        RGB_SetError(error_text, error_text_size, "cannot open pattern file");
        return -1;
    }
    result = -1;
    if ((fseek(file, 0, SEEK_END) != 0) || ((file_size = ftell(file)) < 0) ||
        ((unsigned long)file_size > RGB_PATTERN_MAX_FILE_SIZE) ||
        (fseek(file, 0, SEEK_SET) != 0))
    {
        RGB_SetError(error_text, error_text_size, "pattern file is too large or unreadable");
        goto done;
    }

    saw_header = 0;
    saw_pixels = 1;
    while (fgets(line_buffer, sizeof(line_buffer), file) != NULL)
    {
        if ((strchr(line_buffer, '\n') == NULL) && !feof(file))
        {
            RGB_SetError(error_text, error_text_size, "pattern line is too long");
            goto done;
        }
        line = RGB_Trim(line_buffer);
        if (*line == '\0')
            continue;
        if (!saw_header)
        {
            if (strcmp(line, "RGB_PATTERN_V1") != 0)
            {
                RGB_SetError(error_text, error_text_size, "unsupported pattern header");
                goto done;
            }
            saw_header = 1;
        }
        else if (strncmp(line, "led_count=", 10u) == 0)
        {
            if ((pattern->frame_count != 0u) ||
                (RGB_ParseUnsigned(line + 10u, 1u, RGB_MAX_LED_COUNT, &value) != 0))
            {
                RGB_SetError(error_text, error_text_size, "LED count must be 1 through 10");
                goto done;
            }
            pattern->led_count = (uint8_t)value;
        }
        else if (strncmp(line, "frame ", 6u) == 0)
        {
            if ((pattern->led_count == 0u) || !saw_pixels ||
                (RGB_ParseFrameLine(line, pattern->frame_count, &value) != 0) ||
                (RGB_AppendFrame(pattern, value) != 0))
            {
                RGB_SetError(error_text, error_text_size, "invalid frame index or duration");
                goto done;
            }
            saw_pixels = 0;
        }
        else if (strncmp(line, "leds=", 5u) == 0)
        {
            if (saw_pixels || (RGB_ParsePixels(line + 5u, pattern) != 0))
            {
                RGB_SetError(error_text, error_text_size, "invalid frame pixel list");
                goto done;
            }
            saw_pixels = 1;
        }
        else if ((strncmp(line, "name=", 5u) == 0) ||
                 (strncmp(line, "shape=", 6u) == 0) ||
                 (strncmp(line, "start_index=", 12u) == 0) ||
                 (strncmp(line, "direction=", 10u) == 0) ||
                 (strncmp(line, "path_mode=", 10u) == 0))
        {
            /* Preview metadata does not change the physical RGB frame data. */
        }
        else
        {
            RGB_SetError(error_text, error_text_size, "unknown pattern field");
            goto done;
        }
    }
    if (ferror(file) || !saw_header || (pattern->led_count == 0u) ||
        (pattern->frame_count == 0u) || !saw_pixels)
    {
        RGB_SetError(error_text, error_text_size, "pattern file is incomplete");
        goto done;
    }
    result = 0;

done:
    fclose(file);
    if (result != 0)
        RGB_PatternFree(pattern);
    return result;
}

void RGB_PatternFree(RGB_PATTERN_T *pattern)
{
    if (pattern == NULL)
        return;
    free(pattern->frames);
    memset(pattern, 0, sizeof(*pattern));
}
