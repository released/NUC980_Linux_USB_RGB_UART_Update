#include "update_protocol.h"
#include <string.h>
uint32_t nu_get32(const unsigned char *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
void nu_put32(unsigned char *p, uint32_t n)
{
    p[0] = (unsigned char)n;
    p[1] = (unsigned char)(n >> 8);
    p[2] = (unsigned char)(n >> 16);
    p[3] = (unsigned char)(n >> 24);
}
uint32_t nu_crc32(const unsigned char *p, size_t n, uint32_t prior)
{
    uint32_t c = ~prior;
    size_t i;
    unsigned int bit;
    for (i = 0; i < n; ++i)
    {
        c ^= p[i];
        for (bit = 0; bit < 8; ++bit)
            c = (c >> 1) ^ ((c & 1u) ? 0xedb88320u : 0u);
    }
    return ~c;
}
size_t nu_encode(unsigned char *out, unsigned char op, unsigned char status, uint32_t sequence,
                 uint32_t offset, const unsigned char *data, size_t length)
{
    uint32_t crc;
    if (length > NU_CHUNK || (length && !data))
        return 0;
    memcpy(out, "NUA1", 4);
    out[4] = op;
    out[5] = status;
    out[6] = (unsigned char)length;
    out[7] = (unsigned char)(length >> 8);
    nu_put32(out + 8, sequence);
    nu_put32(out + 12, offset);
    if (length)
        memcpy(out + NU_HEADER, data, length);
    crc = nu_crc32(out, 16, 0);
    crc = nu_crc32(out + NU_HEADER, length, crc);
    nu_put32(out + 16, crc);
    return NU_HEADER + length;
}
int nu_decode(const unsigned char *frame, size_t size)
{
    size_t n;
    uint32_t crc;
    if (size < NU_HEADER || memcmp(frame, "NUA1", 4))
        return -1;
    n = (size_t)frame[6] + ((size_t)frame[7] << 8);
    if (n > NU_CHUNK || size != NU_HEADER + n)
        return -1;
    crc = nu_crc32(frame, 16, 0);
    crc = nu_crc32(frame + NU_HEADER, n, crc);
    return crc == nu_get32(frame + 16) ? 0 : -1;
}
