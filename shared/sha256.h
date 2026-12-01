#ifndef NU_SHA256_H
#define NU_SHA256_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct { uint32_t h[8]; uint64_t bytes; unsigned char block[64]; size_t used; } NU_SHA256;
void nu_sha_init(NU_SHA256 *s);
void nu_sha_update(NU_SHA256 *s,const void *data,size_t length);
void nu_sha_final(NU_SHA256 *s,unsigned char digest[32]);
void nu_hex(const unsigned char digest[32],char text[65]);
#ifdef __cplusplus
}
#endif
#endif
