#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <libusb.h>

#ifdef NDEBUG
#error Probe tests require assertions.
#endif

int rgb_usb_probe_run(void);

struct libusb_context { int tag; };
struct libusb_device { int tag; };
struct libusb_device_handle { int tag; };

enum fault {
    GOOD, INIT_ERROR, LIST_ERROR, DEVICE_ERROR, NO_DEVICE, MULTIPLE,
    CONFIG_ERROR, BAD_ENDPOINT, BAD_HID, OPEN_ERROR, ACTIVE_ERROR,
    DETACH_ERROR, CLAIM_ERROR, CONTROL_ERROR, SHORT_REPORT, EMPTY_REPORT,
    WRONG_REPORT, RELEASE_ERROR, ATTACH_ERROR, OUT_ERROR, SHORT_OUT
};

static struct libusb_context context;
static struct libusb_device device[2];
static struct libusb_device_handle handle;
static libusb_device *device_list[3];
static struct libusb_config_descriptor config;
static struct libusb_interface interface;
static struct libusb_interface_descriptor alt;
static struct libusb_endpoint_descriptor endpoint[2];
static unsigned char hid_extra[9];
static enum fault fault;
static int active;
static int opens, detaches, claims, reads, releases, attaches, closes;
static int list_frees, config_frees, exits;
static char trace[64];
static unsigned int trace_length;
static const unsigned char *report_data;
static unsigned int report_size;
static int writes;
static unsigned char written[2][64];
static int written_size[2];
static const unsigned char wire_report[] = {
    0x06, 0x00, 0xff, 0x09, 0x01, 0xa1, 0x01, 0x15, 0x00,
    0x26, 0xff, 0x00, 0x75, 0x08, 0x95, 0x40, 0x09, 0x01,
    0x81, 0x02, 0x95, 0x40, 0x09, 0x01, 0x91, 0x02, 0xc0
};

static void mark(char code)
{
    assert(trace_length + 1 < sizeof(trace));
    trace[trace_length++] = code;
    trace[trace_length] = '\0';
}

int LIBUSB_CALL libusb_init(libusb_context **out)
{
    mark('i');
    if (fault == INIT_ERROR) return LIBUSB_ERROR_NO_MEM;
    *out = &context;
    return 0;
}

ssize_t LIBUSB_CALL libusb_get_device_list(libusb_context *ctx, libusb_device ***out)
{
    assert(ctx == &context);
    mark('l');
    if (fault == LIST_ERROR) return LIBUSB_ERROR_IO;
    *out = device_list;
    return fault == NO_DEVICE ? 0 : (fault == MULTIPLE ? 2 : 1);
}

int LIBUSB_CALL libusb_get_device_descriptor(libusb_device *dev,
                                            struct libusb_device_descriptor *out)
{
    assert(dev == &device[0] || dev == &device[1]);
    mark('g');
    if (fault == DEVICE_ERROR) return LIBUSB_ERROR_NO_DEVICE;
    memset(out, 0, sizeof(*out));
    out->idVendor = 0x0416;
    out->idProduct = 0x0125;
    return 0;
}

uint8_t LIBUSB_CALL libusb_get_bus_number(libusb_device *dev)
{ assert(dev != NULL); return 2; }
uint8_t LIBUSB_CALL libusb_get_device_address(libusb_device *dev)
{ assert(dev != NULL); return 2; }
int LIBUSB_CALL libusb_get_device_speed(libusb_device *dev)
{ assert(dev != NULL); return LIBUSB_SPEED_FULL; }

int LIBUSB_CALL libusb_get_active_config_descriptor(libusb_device *dev,
                                                   struct libusb_config_descriptor **out)
{
    assert(dev != NULL);
    mark('f');
    if (fault == CONFIG_ERROR) return LIBUSB_ERROR_NOT_FOUND;
    *out = &config;
    return 0;
}

int LIBUSB_CALL libusb_open(libusb_device *dev, libusb_device_handle **out)
{
    assert(dev != NULL);
    ++opens; mark('o');
    if (fault == OPEN_ERROR) return LIBUSB_ERROR_ACCESS;
    *out = &handle;
    return 0;
}

int LIBUSB_CALL libusb_kernel_driver_active(libusb_device_handle *h, int number)
{
    assert(h == &handle && number == 0); mark('k');
    return fault == ACTIVE_ERROR ? LIBUSB_ERROR_IO : active;
}
int LIBUSB_CALL libusb_detach_kernel_driver(libusb_device_handle *h, int number)
{
    assert(h == &handle && number == 0 && active == 1);
    ++detaches; mark('d');
    return fault == DETACH_ERROR ? LIBUSB_ERROR_BUSY : 0;
}
int LIBUSB_CALL libusb_claim_interface(libusb_device_handle *h, int number)
{
    assert(h == &handle && number == 0); ++claims; mark('c');
    return fault == CLAIM_ERROR ? LIBUSB_ERROR_BUSY : 0;
}

int LIBUSB_CALL libusb_control_transfer(libusb_device_handle *h, uint8_t type,
    uint8_t request, uint16_t value, uint16_t index, unsigned char *data,
    uint16_t length, unsigned int timeout)
{
    assert(h == &handle && type == 0x81 && request == 0x06);
    assert(value == 0x2200 && index == 0 && length == report_size);
    assert(timeout == 2000 && claims == 1);
    ++reads; mark('t');
    if (fault == CONTROL_ERROR) return LIBUSB_ERROR_TIMEOUT;
    memcpy(data, report_data, report_size);
    if (fault == WRONG_REPORT) data[0] = 0x05;
    if (fault == SHORT_REPORT) return (int)report_size - 1;
    return fault == EMPTY_REPORT ? 0 : (int)report_size;
}

int LIBUSB_CALL libusb_interrupt_transfer(libusb_device_handle *h, unsigned char ep,
    unsigned char *data, int length, int *transferred, unsigned int timeout)
{
    assert(h == &handle && ep == 0x02 && timeout == 2000);
    assert(writes < 2 && (length == 8 || length == 64));
    memcpy(written[writes], data, (size_t)length);
    written_size[writes++] = length;
    *transferred = fault == OUT_ERROR || fault == SHORT_OUT ? length / 2 : length;
    return fault == OUT_ERROR ? LIBUSB_ERROR_TIMEOUT : 0;
}

int LIBUSB_CALL libusb_release_interface(libusb_device_handle *h, int number)
{
    assert(h == &handle && number == 0); ++releases; mark('r');
    return fault == RELEASE_ERROR ? LIBUSB_ERROR_NO_DEVICE : 0;
}
int LIBUSB_CALL libusb_attach_kernel_driver(libusb_device_handle *h, int number)
{
    assert(h == &handle && number == 0); ++attaches; mark('a');
    return fault == ATTACH_ERROR ? LIBUSB_ERROR_NO_DEVICE : 0;
}
void LIBUSB_CALL libusb_close(libusb_device_handle *h)
{ assert(h == &handle); ++closes; mark('x'); }
void LIBUSB_CALL libusb_free_config_descriptor(struct libusb_config_descriptor *cfg)
{ assert(cfg == &config); ++config_frees; mark('F'); }
void LIBUSB_CALL libusb_free_device_list(libusb_device **list, int unref)
{ assert(list == device_list && unref == 1); ++list_frees; mark('L'); }
void LIBUSB_CALL libusb_exit(libusb_context *ctx)
{ assert(ctx == &context); ++exits; mark('e'); }
const char *LIBUSB_CALL libusb_error_name(int code)
{ return code < 0 ? "EXPECTED_MOCK_ERROR" : "LIBUSB_SUCCESS"; }

static void reset(enum fault test_fault, int driver_active)
{
    static const unsigned char valid_hid[] = {9, 0x21, 0x11, 1, 0, 1, 0x22, 27, 0};
    fault = test_fault;
    active = driver_active;
    opens = detaches = claims = reads = releases = attaches = closes = 0;
    list_frees = config_frees = exits = 0;
    trace_length = 0; trace[0] = '\0';
    report_data = wire_report;
    report_size = (unsigned int)sizeof(wire_report);
    writes = 0;
    memset(written, 0, sizeof(written));
    memset(written_size, 0, sizeof(written_size));
    memset(&config, 0, sizeof(config));
    memset(&interface, 0, sizeof(interface));
    memset(&alt, 0, sizeof(alt));
    memset(endpoint, 0, sizeof(endpoint));
    memcpy(hid_extra, valid_hid, sizeof(hid_extra));
    device_list[0] = &device[0]; device_list[1] = &device[1]; device_list[2] = NULL;
    config.bConfigurationValue = 1; config.bNumInterfaces = 1; config.interface = &interface;
    interface.num_altsetting = 1; interface.altsetting = &alt;
    alt.bInterfaceClass = LIBUSB_CLASS_HID; alt.bNumEndpoints = 2;
    alt.endpoint = endpoint; alt.extra = hid_extra; alt.extra_length = (int)sizeof(hid_extra);
    endpoint[0].bEndpointAddress = 0x81; endpoint[1].bEndpointAddress = 0x02;
    endpoint[0].bmAttributes = endpoint[1].bmAttributes = LIBUSB_TRANSFER_TYPE_INTERRUPT;
    endpoint[0].wMaxPacketSize = endpoint[1].wMaxPacketSize = 64;
    endpoint[0].bInterval = endpoint[1].bInterval = 1;
    if (fault == BAD_ENDPOINT) endpoint[1].bEndpointAddress = 0x81;
    if (fault == BAD_HID) hid_extra[5] = 2;
}

#ifndef RGB_USB_TEST_NO_MAIN
int main(void)
{
    static const struct {
        enum fault fault;
        int active, success, open, detach, claim, read, release, attach, close;
    } cases[] = {
        {GOOD,          0, 1, 1, 0, 1, 1, 1, 0, 1},
        {GOOD,          1, 1, 1, 1, 1, 1, 1, 1, 1},
        {INIT_ERROR,    1, 0, 0, 0, 0, 0, 0, 0, 0},
        {LIST_ERROR,    1, 0, 0, 0, 0, 0, 0, 0, 0},
        {DEVICE_ERROR,  1, 0, 0, 0, 0, 0, 0, 0, 0},
        {NO_DEVICE,     1, 0, 0, 0, 0, 0, 0, 0, 0},
        {MULTIPLE,      1, 0, 0, 0, 0, 0, 0, 0, 0},
        {CONFIG_ERROR,  1, 0, 0, 0, 0, 0, 0, 0, 0},
        {BAD_ENDPOINT,  1, 0, 0, 0, 0, 0, 0, 0, 0},
        {BAD_HID,       1, 0, 0, 0, 0, 0, 0, 0, 0},
        {OPEN_ERROR,    1, 0, 1, 0, 0, 0, 0, 0, 0},
        {ACTIVE_ERROR,  1, 0, 1, 0, 0, 0, 0, 0, 1},
        {DETACH_ERROR,  1, 0, 1, 1, 0, 0, 0, 0, 1},
        {CLAIM_ERROR,   1, 0, 1, 1, 1, 0, 0, 1, 1},
        {CONTROL_ERROR, 1, 0, 1, 1, 1, 1, 1, 1, 1},
        {SHORT_REPORT,  1, 0, 1, 1, 1, 1, 1, 1, 1},
        {EMPTY_REPORT,  1, 0, 1, 1, 1, 1, 1, 1, 1},
        {WRONG_REPORT,  1, 0, 1, 1, 1, 1, 1, 1, 1},
        {RELEASE_ERROR, 1, 0, 1, 1, 1, 1, 1, 1, 1},
        {ATTACH_ERROR,  1, 0, 1, 1, 1, 1, 1, 1, 1}
    };
    unsigned int index;
    int rc;
    for (index = 0; index < sizeof(cases) / sizeof(cases[0]); ++index) {
        reset(cases[index].fault, cases[index].active);
        rc = rgb_usb_probe_run();
        assert((rc == 0) == cases[index].success);
        assert(opens == cases[index].open && detaches == cases[index].detach);
        assert(claims == cases[index].claim && reads == cases[index].read);
        assert(releases == cases[index].release && attaches == cases[index].attach);
        assert(closes == cases[index].close);
        assert(exits == (cases[index].fault != INIT_ERROR));
        assert(list_frees == (cases[index].fault != INIT_ERROR && cases[index].fault != LIST_ERROR));
        if (attaches && releases) assert(strstr(trace, "rax") != NULL);
        if (cases[index].fault == CLAIM_ERROR) assert(strstr(trace, "dcax") != NULL);
        if (cases[index].fault == GOOD) assert(config_frees == 1);
    }
    puts("PASS 20 USB probe selection, request, contract and cleanup scenarios.");
    return 0;
}
#endif
