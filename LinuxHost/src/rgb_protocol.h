#ifndef M032_RGB_PROTOCOL_H
#define M032_RGB_PROTOCOL_H

#include <stddef.h>
#include <stdint.h>

#define RGB_USB_VID                 0x0416u
#define RGB_USB_PID                 0x0125u
#define RGB_REPORT_SIZE             64u
#define RGB_HID_REPORT_SIZE         (RGB_REPORT_SIZE + 1u)
#define RGB_PROTOCOL_MAGIC          0xA5u
#define RGB_PROTOCOL_VERSION        1u
#define RGB_MAX_LED_COUNT           10u
#define RGB_MAX_PAYLOAD_SIZE        58u

#define RGB_CMD_GET_INFO            0x01u
#define RGB_CMD_SET_CONFIG          0x02u
#define RGB_CMD_SET_STATIC          0x03u
#define RGB_CMD_SET_PIXELS          0x04u
#define RGB_CMD_SET_EFFECT          0x05u
#define RGB_CMD_STOP                0x06u
#define RGB_RSP_INFO                0x81u

#define RGB_ORDER_GRB               0u
#define RGB_ORDER_RGB               1u

uint8_t RGB_ProtocolCrc8(const uint8_t *data, size_t length);
int RGB_ProtocolBuild(uint8_t *report, uint8_t sequence, uint8_t command,
                      const uint8_t *payload, size_t payload_length);
int RGB_ProtocolValidate(const uint8_t *report);

#endif
