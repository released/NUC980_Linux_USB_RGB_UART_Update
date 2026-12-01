#ifndef NU_UPDATE_PROTOCOL_H
#define NU_UPDATE_PROTOCOL_H
#include <stddef.h>
#include <stdint.h>
#define NU_HEADER 20u
#define NU_CHUNK 1024u
#define NU_MAX_FILE (8u * 1024u * 1024u)
#define NU_HELLO 1u
#define NU_BEGIN 2u
#define NU_DATA 3u
#define NU_COMMIT 4u
#define NU_ABORT 5u
#define NU_ROLLBACK 6u
#define NU_OK 0u
#define NU_BAD_REQUEST 1u
#define NU_IO_ERROR 2u
#define NU_VERIFY_ERROR 3u
#define NU_STATE_ERROR 4u
#ifdef __cplusplus
extern "C" {
#endif
uint32_t nu_get32(const unsigned char *p);
void nu_put32(unsigned char *p, uint32_t n);
uint32_t nu_crc32(const unsigned char *p, size_t n, uint32_t prior);
size_t nu_encode(unsigned char *out, unsigned char op, unsigned char status,
                 uint32_t sequence, uint32_t offset, const unsigned char *data, size_t length);
int nu_decode(const unsigned char *frame, size_t size);
#ifdef __cplusplus
}
#endif
#endif
