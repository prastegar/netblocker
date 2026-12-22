#include "protocol.h"
#include <string.h>

static bool fits(size_t size, size_t pos, size_t n) {
    return pos <= size && n <= size-pos;
}
static void put32(uint8_t *p, uint32_t v) {
    p[0]=(uint8_t)(v>>24); p[1]=(uint8_t)(v>>16);
    p[2]=(uint8_t)(v>>8); p[3]=(uint8_t)v;
}
static uint32_t get32(const uint8_t *p) {
    return ((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|p[3];
}
static bool valid(const nb_ipc_header *h) {
    return h && h->kind>=NB_IPC_HELLO && h->kind<=NB_IPC_ERROR && h->length<=NB_IPC_MAX_PAYLOAD;
}
bool nb_ipc_header_write(uint8_t *out,size_t size,const nb_ipc_header *h) {
    if(!out || size<NB_IPC_HEADER_SIZE || !valid(h)) return false;
    memcpy(out,"NBIP",4); out[4]=0; out[5]=NB_IPC_VERSION;
    out[6]=(uint8_t)(h->kind>>8); out[7]=(uint8_t)h->kind;
    put32(out+8,h->length); put32(out+12,h->request_id); return true;
}
bool nb_ipc_header_read(const uint8_t *in,size_t size,nb_ipc_header *h) {
    if(!in || !h || size<NB_IPC_HEADER_SIZE || memcmp(in,"NBIP",4) || in[4] || in[5]!=NB_IPC_VERSION) return false;
    nb_ipc_header tmp={.kind=(uint16_t)((in[6]<<8)|in[7]),.length=get32(in+8),.request_id=get32(in+12)};
    if(!valid(&tmp)) return false;
    *h=tmp; return true;
}
bool nb_ipc_put_u32(nb_ipc_writer *w,uint32_t value) {
    if(!w || !w->data || !fits(w->size,w->pos,4)) return false;
    put32(w->data+w->pos,value); w->pos+=4; return true;
}
bool nb_ipc_get_u32(nb_ipc_reader *r,uint32_t *value) {
    if(!r || !r->data || !value || !fits(r->size,r->pos,4)) return false;
    *value=get32(r->data+r->pos); r->pos+=4; return true;
}
bool nb_ipc_put_text(nb_ipc_writer *w,const char *text,size_t length) {
    if(!w || !w->data || !text || length>NB_IPC_MAX_PAYLOAD || !fits(w->size,w->pos,4) || !fits(w->size,w->pos+4,length) || memchr(text,0,length)) return false;
    put32(w->data+w->pos,(uint32_t)length);
    memcpy(w->data+w->pos+4,text,length); w->pos+=4+length; return true;
}
bool nb_ipc_get_text(nb_ipc_reader *r,char *out,size_t capacity) {
    if(!r || !out || !capacity) return false;
    nb_ipc_reader tmp=*r; uint32_t n;
    if(!nb_ipc_get_u32(&tmp,&n) || n>NB_IPC_MAX_PAYLOAD || n>=capacity || !fits(tmp.size,tmp.pos,n) || memchr(tmp.data+tmp.pos,0,n)) return false;
    memcpy(out,tmp.data+tmp.pos,n); out[n]=0; tmp.pos+=n; *r=tmp; return true;
}
