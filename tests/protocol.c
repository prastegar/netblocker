#include "protocol.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void) {
    uint8_t b[64]={0}; nb_ipc_header h={NB_IPC_STATE,8,0x12345678}, decoded={0};
    assert(nb_ipc_header_write(b,sizeof b,&h));
    assert(!memcmp(b,"NBIP\0\1\0\4\0\0\0\10\22\64\126\170",16));
    assert(nb_ipc_header_read(b,16,&decoded));
    assert(decoded.kind==h.kind && decoded.length==8 && decoded.request_id==h.request_id);
    for(size_t i=0;i<16;i++) assert(!nb_ipc_header_read(b,i,&decoded));
    b[5]=2; assert(!nb_ipc_header_read(b,16,&decoded)); b[5]=1;
    b[7]=99; assert(!nb_ipc_header_read(b,16,&decoded)); b[7]=4;
    b[8]=255; assert(!nb_ipc_header_read(b,16,&decoded));
    h.length=NB_IPC_MAX_PAYLOAD+1; assert(!nb_ipc_header_write(b,sizeof b,&h));
    nb_ipc_writer w={b,sizeof b,0};
    assert(nb_ipc_put_u32(&w,UINT32_MAX)); assert(nb_ipc_put_text(&w,"hello",5));
    assert(!nb_ipc_put_text(&w,"a\0b",3)); assert(w.pos==13);
    nb_ipc_reader r={b,w.pos,0}; uint32_t v; char s[6];
    assert(nb_ipc_get_u32(&r,&v) && v==UINT32_MAX);
    assert(!nb_ipc_get_text(&r,s,5) && r.pos==4);
    assert(nb_ipc_get_text(&r,s,sizeof s) && !strcmp(s,"hello") && r.pos==13);
    assert(!nb_ipc_get_u32(&r,&v));
    for(size_t i=4;i<13;i++) {r=(nb_ipc_reader){b,i,4}; assert(!nb_ipc_get_text(&r,s,sizeof s) && r.pos==4);}
    b[9]=0; r=(nb_ipc_reader){b,13,4}; assert(!nb_ipc_get_text(&r,s,sizeof s));
    w.pos=SIZE_MAX; assert(!nb_ipc_put_u32(&w,0));
    puts("protocol tests passed"); return 0;
}
