#include <stdio.h>
#include <string.h>

#include "rgb_protocol.h"

static int Check(int condition, const char *message)
{
    if (!condition)
    {
        fprintf(stderr, "FAIL: %s\n", message);
        return 1;
    }
    return 0;
}

int main(void)
{
    uint8_t report[RGB_REPORT_SIZE];
    uint8_t payload[3];
    int failures;

    failures = 0;
    payload[0] = 10u;
    payload[1] = RGB_ORDER_GRB;
    payload[2] = 255u;
    failures += Check(RGB_ProtocolBuild(report, 0x7Bu, RGB_CMD_SET_CONFIG,
                                        payload, sizeof(payload)) == 0,
                      "build SET_CONFIG");
    failures += Check(report[0] == 0xA5u, "magic");
    failures += Check(report[1] == 0x01u, "version");
    failures += Check(report[2] == 0x02u, "command");
    failures += Check(report[3] == 0x7Bu, "sequence");
    failures += Check(report[4] == 0x03u, "payload length");
    failures += Check(report[5] == 10u && report[6] == 0u && report[7] == 255u,
                      "payload bytes");
    failures += Check(report[63] == 0xD1u, "independent CRC vector");
    failures += Check(RGB_ProtocolValidate(report), "valid report");
    report[7] ^= 1u;
    failures += Check(!RGB_ProtocolValidate(report), "reject changed payload");
    failures += Check(RGB_ProtocolBuild(report, 0u, RGB_CMD_STOP, NULL, 0u) == 0,
                      "build empty payload");
    failures += Check(RGB_ProtocolBuild(report, 0u, RGB_CMD_STOP, payload,
                                        RGB_MAX_PAYLOAD_SIZE + 1u) != 0,
                      "reject oversized payload");
    if (failures == 0)
        printf("PASS: protocol tests\n");
    return failures == 0 ? 0 : 1;
}
