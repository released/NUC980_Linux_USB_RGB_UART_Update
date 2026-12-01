#include "rgb_protocol.h"

#include <string.h>

uint8_t RGB_ProtocolCrc8(const uint8_t *data, size_t length)
{
    size_t index;
    uint8_t bit;
    uint8_t crc;

    crc = 0u;
    for (index = 0u; index < length; index++)
    {
        crc ^= data[index];
        for (bit = 0u; bit < 8u; bit++)
        {
            if ((crc & 0x80u) != 0u)
                crc = (uint8_t)((crc << 1) ^ 0x07u);
            else
                crc = (uint8_t)(crc << 1);
        }
    }
    return crc;
}

int RGB_ProtocolBuild(uint8_t *report, uint8_t sequence, uint8_t command,
                      const uint8_t *payload, size_t payload_length)
{
    if ((report == NULL) || (payload_length > RGB_MAX_PAYLOAD_SIZE))
        return -1;
    if ((payload_length != 0u) && (payload == NULL))
        return -1;

    memset(report, 0, RGB_REPORT_SIZE);
    report[0] = RGB_PROTOCOL_MAGIC;
    report[1] = RGB_PROTOCOL_VERSION;
    report[2] = command;
    report[3] = sequence;
    report[4] = (uint8_t)payload_length;
    if (payload_length != 0u)
        memcpy(&report[5], payload, payload_length);
    report[RGB_REPORT_SIZE - 1u] = RGB_ProtocolCrc8(report, RGB_REPORT_SIZE - 1u);
    return 0;
}

int RGB_ProtocolValidate(const uint8_t *report)
{
    if (report == NULL)
        return 0;
    if ((report[0] != RGB_PROTOCOL_MAGIC) ||
        (report[1] != RGB_PROTOCOL_VERSION) ||
        (report[4] > RGB_MAX_PAYLOAD_SIZE))
        return 0;
    return RGB_ProtocolCrc8(report, RGB_REPORT_SIZE - 1u) ==
           report[RGB_REPORT_SIZE - 1u];
}
