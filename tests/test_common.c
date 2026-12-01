#include "update_protocol.h"
#include "sha256.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#ifdef NDEBUG
#error Tests require assertions.
#endif
int main(void)
{
    NU_SHA256 sha;
    unsigned char digest[32],frame[NU_HEADER+NU_CHUNK],data[NU_CHUNK];
    char hex[65];
    size_t n,i;
    assert(nu_crc32((const unsigned char *)"123456789",9,0)==0xcbf43926u);
    assert(nu_crc32((const unsigned char *)"56789",5,nu_crc32((const unsigned char *)"1234",4,0))==0xcbf43926u);
    nu_sha_init(&sha);nu_sha_final(&sha,digest);nu_hex(digest,hex);
    assert(!strcmp(hex,"e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"));
    nu_sha_init(&sha);nu_sha_update(&sha,"a",1);nu_sha_update(&sha,"bc",2);nu_sha_final(&sha,digest);nu_hex(digest,hex);
    assert(!strcmp(hex,"ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));
    memset(data,'a',sizeof(data));nu_sha_init(&sha);
    for(i=0;i<1000;++i)nu_sha_update(&sha,data,1000);
    nu_sha_final(&sha,digest);nu_hex(digest,hex);
    assert(!strcmp(hex,"cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0"));
    for(n=0;n<=NU_CHUNK;++n){
        for(i=0;i<n;++i)data[i]=(unsigned char)(i*13+n);
        assert(nu_encode(frame,NU_DATA,0,0x12345678,0x10203040,data,n)==NU_HEADER+n);
        assert(nu_decode(frame,NU_HEADER+n)==0);
        assert(nu_get32(frame+8)==0x12345678 && nu_get32(frame+12)==0x10203040);
        frame[12]^=1;assert(nu_decode(frame,NU_HEADER+n)!=0);frame[12]^=1;
        if(n){frame[NU_HEADER+n-1]^=1;assert(nu_decode(frame,NU_HEADER+n)!=0);}
    }
    assert(nu_encode(frame,1,0,0,0,data,NU_CHUNK+1)==0);
    assert(nu_encode(frame,1,0,0,0,NULL,1)==0);
    assert(nu_decode(frame,4)!=0);
    puts("PASS SHA256 known vectors, CRC32 vectors and 1025 framed payload boundaries/corruptions.");
    return 0;
}
