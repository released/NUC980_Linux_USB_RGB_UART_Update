#define _POSIX_C_SOURCE 200809L

#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "rgb_pattern.h"

static int Check(int condition, const char *message)
{
    if (!condition)
    {
        fprintf(stderr, "FAIL: %s\n", message);
        return 1;
    }
    return 0;
}

static int WriteTemporaryPattern(const char *text, char *path, size_t path_size)
{
    int descriptor;
    FILE *file;

    if (path_size < sizeof("/tmp/m032_rgb_pattern_XXXXXX"))
        return -1;
    strcpy(path, "/tmp/m032_rgb_pattern_XXXXXX");
    descriptor = mkstemp(path);
    if (descriptor < 0)
        return -1;
    file = fdopen(descriptor, "wb");
    if (file == NULL)
    {
        close(descriptor);
        unlink(path);
        return -1;
    }
    if (fputs(text, file) == EOF)
    {
        fclose(file);
        unlink(path);
        return -1;
    }
    if (fclose(file) != 0)
    {
        unlink(path);
        return -1;
    }
    return 0;
}

int main(void)
{
    static const char valid_pattern[] =
        "RGB_PATTERN_V1\n"
        "name=Linux test\n"
        "led_count=3\n"
        "shape=Ring\n"
        "frame 0 duration=80\n"
        "leds=FF0000 00FF00 0000FF\n"
        "frame 1 duration=250\n"
        "leds=000000 112233 AABBCC\n";
    static const char invalid_pattern[] =
        "RGB_PATTERN_V1\n"
        "led_count=11\n"
        "frame 0 duration=80\n"
        "leds=FF0000\n";
    RGB_PATTERN_T pattern;
    char path[64];
    char error_text[160];
    int failures;

    failures = 0;
    failures += Check(WriteTemporaryPattern(valid_pattern, path, sizeof(path)) == 0,
                      "create valid fixture");
    error_text[0] = '\0';
    failures += Check(RGB_PatternLoad(path, &pattern, error_text, sizeof(error_text)) == 0,
                      "load valid pattern");
    unlink(path);
    if (failures == 0)
    {
        failures += Check(pattern.led_count == 3u, "LED count");
        failures += Check(pattern.frame_count == 2u, "frame count");
        failures += Check(pattern.frames[0].duration_ms == 80u, "first duration");
        failures += Check(pattern.frames[1].duration_ms == 250u, "second duration");
        failures += Check(pattern.frames[0].pixels[0] == 0xFFu &&
                          pattern.frames[0].pixels[4] == 0xFFu &&
                          pattern.frames[0].pixels[8] == 0xFFu,
                          "RGB pixels");
        RGB_PatternFree(&pattern);
    }

    failures += Check(WriteTemporaryPattern(invalid_pattern, path, sizeof(path)) == 0,
                      "create invalid fixture");
    error_text[0] = '\0';
    failures += Check(RGB_PatternLoad(path, &pattern, error_text, sizeof(error_text)) != 0,
                      "reject more than 10 LEDs");
    unlink(path);
    if (failures == 0)
        printf("PASS: pattern tests\n");
    return failures == 0 ? 0 : 1;
}
