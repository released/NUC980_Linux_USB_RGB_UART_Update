#ifndef NU_UPDATE_STORE_H
#define NU_UPDATE_STORE_H
#include "update_protocol.h"
#define NU_PATH 768
typedef struct {
    char root[NU_PATH], temporary[NU_PATH], wanted[65];
    uint32_t size, received;
    int fd,journal_owned;
    unsigned char host_elf[20];
} NU_STORE;
int nu_store_init(NU_STORE *s,const char *root);
int nu_store_recover(NU_STORE *s);
int nu_store_state(NU_STORE *s,char current[65],char previous[65]);
int nu_store_begin(NU_STORE *s,uint32_t size,const unsigned char digest[32]);
int nu_store_data(NU_STORE *s,uint32_t offset,const unsigned char *data,size_t length);
int nu_store_commit(NU_STORE *s);
int nu_store_rollback(NU_STORE *s);
int nu_store_seed(NU_STORE *s,const char *file);
void nu_store_abort(NU_STORE *s);
#endif
