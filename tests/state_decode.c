#include "state_decode.h"
#include "state_export.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>
#if NB_STATE_SCHEMA != 7
#error "Mixed netBlocker sources. Restore matching schema 7 headers, service and dashboard files."
#else
static UI ui;
static nb_view_state view, saved;
static uint8_t bytes[NB_IPC_MAX_PAYLOAD];
static size_t encode(void) {
    nb_ipc_writer w={bytes,sizeof bytes,0};
    assert(nb_state_export(&w,&ui)); return w.pos;
}
static void reject(size_t n) {
    nb_ipc_reader r={bytes,n,0};
    assert(!nb_state_decode(&r,&view)); assert(r.pos==0);
    assert(!memcmp(&view,&saved,sizeof view));
}
int main(void) {
    ui.cfg.nr=1; strcpy(ui.cfg.rules[0].domain,"example.org"); ui.cfg.rules[0].allow=true;
    ui.cfg.np=1; ui.cfg.profiles[0].mode=DENY_DNS;
    strcpy(ui.cfg.profiles[0].title,"TEST00001");
    strcpy(ui.cfg.profiles[0].name,"Test game");
    strcpy(ui.tools.search,"example");
    ui.tools.suggestions=1;
    strcpy(ui.live.events[0].game,ui.cfg.profiles[0].title);
    ui.live.events[0].hits=3;
    ui.live.events[0].temporary=1;
    ui.live.games[0]=(GameTotals){120,12,4,3};
    ui.live.used=1; ui.live.events[0].reason=PERSONAL; ui.live.events[0].type=28;
    ui.tab=RULES; ui.row=1; ui.dialog=REMOVE; ui.now=UINT32_MAX;
    size_t n=encode(); nb_ipc_reader r={bytes,n,0};
    assert(nb_state_decode(&r,&view) && r.pos==n);
    assert(view.cfg.nr==1 && view.cfg.rules[0].allow && !strcmp(view.cfg.rules[0].domain,"example.org"));
    assert(view.cfg.profiles[0].mode==DENY_DNS && view.live.events[0].type==28 && view.now==UINT32_MAX);
    assert(view.live.games[0].seconds==120 && view.live.games[0].routed==3);
    assert(view.tools.suggestions==1 && !strcmp(view.tools.search,"example"));
    const Event *event=&view.live.events[0];
    assert(event->temporary==1 && event->hits==3 && !strcmp(event->game,"TEST00001"));
    assert(!strcmp(game_label(&view.cfg,event->game),"Test game"));
    assert(view.row==1 && view.dialog==REMOVE); memcpy(&saved,&view,sizeof view);
    for(size_t i=0;i<n;i++) reject(i);
    reject(n+1); bytes[3]=NB_STATE_SCHEMA+1; reject(n);
    ui.tools.cursor=TOOL_COUNT;reject(encode());ui.tools.cursor=0;
    ui.tools.duration=4;reject(encode());ui.tools.duration=0;
    ui.tools.suggestions=2;reject(encode());ui.tools.suggestions=0;
    ui.cfg.refresh=4;reject(encode());ui.cfg.refresh=0;
    ui.dialog=UPDATE_OFFER; reject(encode()); ui.dialog=REMOVE;
    ui.live.games[0].denied=10;reject(encode());ui.live.games[0].denied=4;
    ui.row=0; reject(encode()); ui.row=1;
    ui.cfg.resolver=3; reject(encode()); ui.cfg.resolver=0;
    ui.live.events[0].reason=65535; reject(encode()); ui.live.events[0].reason=PERSONAL;
    ui.cfg.manual=2; reject(encode()); ui.cfg.manual=0;
    ui.cfg.profiles[0].mask=1; reject(encode()); ui.cfg.profiles[0].mask=0;
    ui.live.detector=3; reject(encode()); ui.live.detector=0;
    ui.cfg.presets=8; reject(encode()); ui.cfg.presets=0;
    ui.dialog=PICK; ui.cfg.nr=MAX_PERSONAL; ui.cfg.nl=MAX_LISTS; ui.cfg.np=MAX_PROFILES; ui.nfiles=FILES; ui.live.used=RECENT;
    n=encode(); r=(nb_ipc_reader){bytes,n,0}; assert(nb_state_decode(&r,&view));
    assert(view.cfg.nr==MAX_PERSONAL && view.nfiles==FILES);
    ui.dialog=APP_PICKER;ui.tab=PROFILES;ui.apps.total=ui.apps.shown=TILE_COUNT;
    for(unsigned i=0;i<TILE_COUNT;i++) {
        AppTile *t=&ui.apps.tiles[i];t->icon=1;memset(t->rgb,35,sizeof t->rgb);
        snprintf(t->id,TITLE,"DEMO%05u",i);strcpy(t->name,"Library item");
    }
    n=encode();r=(nb_ipc_reader){bytes,n,0};assert(nb_state_decode(&r,&view));
    assert(view.apps.tiles[9].rgb[TILE_BYTES-1]==35 && n<NB_IPC_MAX_PAYLOAD);
    saved=view;reject(n-1);reject(n-10000);
    // Corrupt the page header on the wire. The exporter itself also rejects invalid indices.
    size_t off=n-TILE_COUNT*(4+4+9+4+strlen("Library item")+TILE_BYTES)-7*4;
    bytes[off+4*4+3]=10;reject(n);bytes[off+4*4+3]=0;
    bytes[off+2*4+3]=5;reject(n);bytes[off+2*4+3]=0;
    bytes[off+4]=1;reject(n);
    ui.apps.cursor=10;
    {nb_ipc_writer w={bytes,sizeof bytes,0};assert(!nb_state_export(&w,&ui));}
    puts("state decode tests passed");
}
#endif
