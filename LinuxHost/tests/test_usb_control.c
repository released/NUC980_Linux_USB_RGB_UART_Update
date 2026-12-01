/* Share the independently controlled USB transport mock, not the production session. */
#define RGB_USB_TEST_NO_MAIN
#include "test_usb_probe.c"
#ifdef _WIN32
#include <windows.h>
#else
#include <time.h>
#endif

static unsigned long long wall_milliseconds(void)
{
#ifdef _WIN32
    return GetTickCount64();
#else
    struct timespec now;
    assert(clock_gettime(CLOCK_MONOTONIC, &now) == 0);
    return (unsigned long long)now.tv_sec * 1000u + (unsigned long long)now.tv_nsec / 1000000u;
#endif
}

int rgb_usb_control_run(int argc, char **argv);

static const unsigned char vendor_wire[] = {
    0x05, 0x01, 0x09, 0x00, 0xa1, 0x01, 0x85, 0x01, 0x15, 0x00, 0x25, 0xff, 0x19, 0x01,
    0x29, 0x08, 0x95, 0x07, 0x75, 0x08, 0x81, 0x02, 0x19, 0x01, 0x29, 0x08, 0x91, 0x02,
    0x85, 0x02, 0x15, 0x00, 0x25, 0xff, 0x95, 0x07, 0x75, 0x08, 0x19, 0x01, 0x29, 0x08,
    0x91, 0x02, 0x85, 0x03, 0x15, 0x00, 0x25, 0xff, 0x95, 0x07, 0x75, 0x08, 0x19, 0x01,
    0x29, 0x08, 0x91, 0x02, 0x06, 0x00, 0xff, 0x09, 0x01, 0xa1, 0x01, 0x85, 0x04, 0x09,
    0x01, 0x15, 0x00, 0x25, 0xff, 0x75, 0x08, 0x96, 0x2d, 0x01, 0xb1, 0x02, 0xc0, 0xc0
};

static void vendor_device(void)
{
    report_data = vendor_wire;
    report_size = (unsigned int)sizeof(vendor_wire);
    hid_extra[7] = (unsigned char)report_size;
}

static void cleanup_checked(void)
{
    assert(releases == 1 && attaches == 1 && closes == 1 && exits == 1);
    assert(strstr(trace, "rax") != NULL);
}

int main(void)
{
    char *static_args[] = {"test", "custom", "static", "6", "grb", "255", "0", "0", "32"};
    char *effect_args[] = {"test", "custom", "effect", "6", "rgb", "1", "255", "80", "0", "128", "32", "1"};
    char *off_args[] = {"test", "custom", "off"};
    char *check_args[] = {"test", "custom", "check"};
    const unsigned char config_prefix[] = {0xa5, 1, 2, 0, 3, 6, 0, 32};
    const unsigned char static_prefix[] = {0xa5, 1, 5, 1, 7, 0, 255, 0, 0, 128, 32, 0};
    const unsigned char effect_prefix[] = {0xa5, 1, 5, 1, 7, 1, 255, 80, 0, 128, 32, 1};
    const unsigned char stripe[] = {2, 1, 6, 0, 0, 0, 0, 0};
    const unsigned char mode[] = {3, 1, 0x11, 255, 0, 0, 32, 128};
    const unsigned char vendor_off[] = {3, 1, 0x10, 0, 0, 0, 0, 128};
    const char *invalid[] = {"0", "11", "-1", "+6", "6x", "", "999999999999999999999"};
    unsigned int index;
    unsigned long long started;

    reset(GOOD, 1);
    started = wall_milliseconds();
    assert(rgb_usb_control_run(9, static_args) == 0 && writes == 2);
    assert(wall_milliseconds() - started >= 200u);
    assert(written_size[0] == 64 && written_size[1] == 64);
    assert(memcmp(written[0], config_prefix, sizeof(config_prefix)) == 0);
    assert(memcmp(written[1], static_prefix, sizeof(static_prefix)) == 0);
    cleanup_checked();

    reset(GOOD, 1);
    assert(rgb_usb_control_run(12, effect_args) == 0 && writes == 2);
    assert(memcmp(written[1], effect_prefix, sizeof(effect_prefix)) == 0);
    cleanup_checked();

    reset(GOOD, 1);
    assert(rgb_usb_control_run(3, off_args) == 0 && writes == 1 && written[0][2] == 6);
    cleanup_checked();

    reset(GOOD, 1);
    assert(rgb_usb_control_run(3, check_args) == 0 && writes == 0);
    cleanup_checked();

    static_args[1] = "vendor";
    reset(GOOD, 1); vendor_device();
    assert(rgb_usb_control_run(9, static_args) == 0 && writes == 2);
    assert(written_size[0] == 8 && written_size[1] == 8);
    assert(memcmp(written[0], stripe, sizeof(stripe)) == 0);
    assert(memcmp(written[1], mode, sizeof(mode)) == 0);
    cleanup_checked();

    off_args[1] = "vendor";
    reset(GOOD, 1); vendor_device();
    assert(rgb_usb_control_run(3, off_args) == 0 && writes == 1);
    assert(memcmp(written[0], vendor_off, sizeof(vendor_off)) == 0);
    cleanup_checked();

    /* The same VID/PID never selects a protocol automatically. */
    reset(GOOD, 1);
    assert(rgb_usb_control_run(9, static_args) == 1 && writes == 0);
    cleanup_checked();
    static_args[1] = "custom";
    reset(GOOD, 1); vendor_device();
    assert(rgb_usb_control_run(9, static_args) == 1 && writes == 0);
    cleanup_checked();

    for (index = 0; index < sizeof(invalid) / sizeof(invalid[0]); ++index) {
        reset(GOOD, 1); static_args[3] = (char *)invalid[index];
        assert(rgb_usb_control_run(9, static_args) == 2 && opens == 0 && exits == 0);
    }
    static_args[3] = "6";
    effect_args[5] = "5";
    reset(GOOD, 1);
    assert(rgb_usb_control_run(12, effect_args) == 2 && opens == 0);
    effect_args[5] = "1"; effect_args[9] = "0";
    reset(GOOD, 1);
    assert(rgb_usb_control_run(12, effect_args) == 2 && opens == 0);
    effect_args[9] = "128"; effect_args[11] = "2";
    reset(GOOD, 1);
    assert(rgb_usb_control_run(12, effect_args) == 2 && opens == 0);

    reset(OUT_ERROR, 1);
    assert(rgb_usb_control_run(9, static_args) == 1 && writes == 1);
    cleanup_checked();
    reset(SHORT_OUT, 1);
    assert(rgb_usb_control_run(9, static_args) == 1 && writes == 1);
    cleanup_checked();
    reset(ATTACH_ERROR, 1);
    assert(rgb_usb_control_run(9, static_args) == 1 && writes == 2);
    cleanup_checked();
    puts("PASS USB control wire profiles, payloads, input boundaries, no-retry and cleanup.");
    return 0;
}
