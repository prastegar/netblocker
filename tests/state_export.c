#include "state_export.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>
static UI ui;
static uint8_t bytes[NB_IPC_MAX_PAYLOAD], other[NB_IPC_MAX_PAYLOAD];
int main(void) {
    nb_ipc_writer w={bytes,sizeof bytes,0};
    assert(nb_state_export(&w,&ui));
    size_t n=w.pos;
    assert(n>4 && bytes[0]==0 && bytes[3]==NB_STATE_SCHEMA);
    strcpy(ui.pending_path,"private-path"); ui.pending_idx=42; ui.ready=true;
    strcpy(ui.input,"discarded text"); strcpy(ui.files[0],"test.txt"); ui.nfiles=1;
    strcpy(ui.draft.name,"draft"); strcpy(ui.inspected.domain,"example.org");
    nb_ipc_writer w2={other,sizeof other,0};
    assert(nb_state_export(&w2,&ui) && w2.pos==n && !memcmp(bytes,other,n));
    ui.cfg.nr=MAX_PERSONAL; ui.cfg.nl=MAX_LISTS; ui.cfg.np=MAX_PROFILES;
    ui.dialog=PICK; ui.live.used=RECENT; ui.nfiles=FILES;
    for(unsigned i=0;i<MAX_PERSONAL;i++) memset(ui.cfg.rules[i].domain,'a',NAME-1);
    for(unsigned i=0;i<MAX_LISTS;i++) memset(ui.cfg.lists[i].source,'b',SOURCE-1);
    for(unsigned i=0;i<FILES;i++) memset(ui.files[i],'c',255);
    w.pos=0; assert(nb_state_export(&w,&ui)); assert(w.pos>n);
    size_t full=w.pos; w.pos=0; w.size=full-1;
    assert(!nb_state_export(&w,&ui) && w.pos==0);
    w.size=sizeof bytes; ui.cfg.nr=MAX_PERSONAL+1;
    assert(!nb_state_export(&w,&ui) && w.pos==0);
    ui.cfg.nr=MAX_PERSONAL; ui.nfiles=-1;
    assert(!nb_state_export(&w,&ui) && w.pos==0);
    ui.dialog=TYPING; ui.nfiles=FILES; memset(ui.input,'x',sizeof ui.input);
    assert(!nb_state_export(&w,&ui) && w.pos==0);
    puts("state export tests passed");
}
