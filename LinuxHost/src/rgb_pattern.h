#ifndef M032_RGB_PATTERN_H
#define M032_RGB_PATTERN_H

#include <stddef.h>
#include <stdint.h>

#include "rgb_protocol.h"

#define RGB_PATTERN_MAX_FRAMES      4096u
#define RGB_PATTERN_MAX_FILE_SIZE   (4u * 1024u * 1024u)

typedef struct
{
    uint16_t duration_ms;
    uint8_t pixels[RGB_MAX_LED_COUNT * 3u];
} RGB_PATTERN_FRAME_T;

typedef struct
{
    uint8_t led_count;
    size_t frame_count;
    RGB_PATTERN_FRAME_T *frames;
} RGB_PATTERN_T;

int RGB_PatternLoad(const char *path, RGB_PATTERN_T *pattern,
                    char *error_text, size_t error_text_size);
void RGB_PatternFree(RGB_PATTERN_T *pattern);

#endif
