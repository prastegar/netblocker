#include "render.h"
#include "state_export.h"
#include <stdlib.h>
#include <string.h>
#include <errno.h>
// Illustrative offline fixture for the actual tile renderer.
static void sample_apps(UI *u) {
    static const char *names[]={"Aurora Circuit","Blue Horizon","Canyon Run","Deep Current","Ember Peak",
        "Film Room","Golden Hour","High Tide","In Orbit","Jade Valley"};
    static const unsigned colors[][3]={
        {0x351254,0xe96599,0xffcb90},{0x2446aa,0x61d8e6,0xffffbf},{0x9b273a,0xff9267,0xffe6a3},
        {0x142359,0x1abda6,0x8bf8ec},{0x471440,0xfc6135,0xffdf7c},{0x151f54,0x7763d4,0xffa4b8},
        {0xbd422a,0xffc745,0xffffdd},{0x104580,0x2a97c4,0xb7ffed},{0x180e48,0x693fc8,0xebadfa},
        {0x06463f,0x3ab690,0xf5ed99}};
    u->tab=PROFILES;u->dialog=APP_PICKER;u->apps.flags=FROM_API;u->apps.total=23;
    u->apps.shown=TILE_COUNT;u->apps.cursor=2;
    for(unsigned i=0;i<TILE_COUNT;i++) {
        AppTile *t=u->apps.tiles+i;
        snprintf(t->id,TITLE,"DEMO%05u",i+1);strcpy(t->name,names[i]);t->icon=1;
        for(int y=0;y<128;y++) for(int x=0;x<128;x++) {
            int dx=x-35-(int)(i*19%62),dy=y-42-(int)(i*7%22);
            int r=17+(int)(i*5%16);
            int ridge=abs((x+17*(int)i)%86-43);
            for(unsigned k=0;k<3;k++) {
                int a=(colors[i][0]>>(16-k*8))&255,b=(colors[i][1]>>(16-k*8))&255;
                int v=(a*(128-y)+b*y)/128;
                if(dx*dx+dy*dy<r*r && (i%2 || y<49 || y%5!=0)) v=(colors[i][2]>>(16-k*8))&255;
                if(y>63+ridge*2/3) v=(a+b)/3;
                if(y>84+abs((x+12*(int)i)%123-61)/2) v=a/2;
                if(y>117-x/7) v=a/3;
                t->rgb[3*(128*y+x)+k]=(unsigned char)v;
            }
        }
    }
}
int main(int argc,char **argv) {
    static UI u;
    defaults(&u.cfg);
    if(argc>1 && atoi(argv[1])==OPTIONS) u.updates=(UpdateState){.enabled=true,.managed=true,.available=true,.latest="0.10.3",
                            .status="A verified release is available."};
    u.live.revision=1;u.live.count=4;
    const char *d[]={"ps5.np.playstation.net","us.np.stun.playstation.net","telemetry-console.api.playstation.com","fuk01.ps5.update.playstation.net"};
    Policy *policy=compile_policy(&u.cfg);
    if(!policy) return 1;
    u.live.used=4;
    for(unsigned i=0;i<4;i++){
        strcpy(u.live.events[i].domain,d[i]);
        u.live.events[i].type=1;u.live.events[i].reason=(uint16_t)decide(policy,d[i]);
        if(u.live.events[i].reason>=PERSONAL) u.live.blocked++;
        u.live.events[i].when=1778000000-i*13;
    }
    release_policy(policy);
    u.cfg.lists[0]=(List){"https://example.org/filters/privacy.txt",1,13287,true,true};
    u.cfg.lists[1]=(List){"my-console-list.txt",2,43,false,false};
    u.cfg.nl=2;
    u.cfg.lists[0].enabled=false;
    u.cfg.profiles[0]=(Profile){"YouTube","",DENY_LIST,3};
    u.cfg.profiles[1]=(Profile){"Racing game","DEMO00001",ONLY_LIST,2};
    u.cfg.profiles[2]=(Profile){"Offline play","",DENY_DNS,0};
    u.cfg.np=3;
    u.live.detector=2;
    u.live.games[1]=(GameTotals){4972,846,97,32};
    int first=1;
    if(argc>1 && !strcmp(argv[1],"health")) {
        step(&u,SQUARE);
        strcpy(u.tools.health,"Resolver 1.1.1.1    /    Answer in 24 ms");
        strcpy(u.tools.filtering,"Blocked update.playstation.net locally in 1 ms");
        u.cfg.refresh=2;u.tools.timers=1;first++;
    }
    if(argc>1 && !strcmp(argv[1],"suggestions")) {
        Status sample=u.live;sample.used=sample.count=15;
        for(unsigned i=0;i<sample.used;i++) {
            Event *e=sample.events+i;
            strcpy(e->game,"DEMO00001");
            strcpy(e->domain,i<8?"matchmaking.example.org":i<12?"friends.example.org":"metrics.example.org");
            e->reason=i<12?IMPORTED:PERSONAL;e->type=1;e->when=1778000000-i;
        }
        u.tab=LOG;u.tools.suggestions=1;
        refresh_activity(&u,&sample);first++;
    }
    if(argc>1 && (!strcmp(argv[1],"offer") || !strcmp(argv[1],"external") || !strcmp(argv[1],"auto"))) {
        u.updates=(UpdateState){.enabled=true,.managed=strcmp(argv[1],"external")!=0,
                               .available=true,.latest="0.10.3",.status="A verified release is available."};
        if(!strcmp(argv[1],"auto")) {
            u.dialog=UPDATE_PANEL;u.update_row=1;u.updates.automatic=true;u.updates.available=false;
            strcpy(u.updates.latest,NB_VERSION);strcpy(u.updates.status,"No newer signed release.");
        } else if(!offer_update(&u)) return 1;
        first++;
    }
    if(argc>1 && !strcmp(argv[1],"apps")) {sample_apps(&u);first++;}
    if(argc>1 && !strcmp(argv[1],"rules")) {
        u.tab=RULES;u.row=1;u.cfg.nr=2;
        u.cfg.rules[0]=(Rule){"metrics.example.org",false};
        u.cfg.rules[1]=(Rule){"media.example.org",true};
        first++;
    }
    if(argc>1 && !strcmp(argv[1],"routing")) {
        // Routing review compiles the current policy. This standalone
        // fixture has no on-disk list cache or profile attachments.
        u.cfg.nl=0;u.cfg.np=0;
        u.tab=RULES;u.dialog=ROUTE_LIST;
        u.cfg.routes.count=2;
        u.cfg.routes.items[0]=(Route){.domain="lobby.example.org",.v4="192.168.1.50",.v6="fd00::50",.title="DEMO00001",.name="Local game server",.enabled=1};
        u.cfg.routes.items[1]=(Route){.domain="media.example.org",.v4="192.168.1.12",.name="Home media",.enabled=0};
        u.routing.cursor=FIRST_ROUTE;u.routing.slot=MAX_ROUTES;
        first++;
    }
    if(argc>1 && !strcmp(argv[1],"diagnostics")) {
        u.tab=LOG;u.dialog=DIAGNOSTICS;
        u.diag=(DiagPage){.mode=DIAG_STOPPED,.elapsed=112,.total=16,.blocked=6,.psn=3,
            .errors=2,.shown=5,.matches=5,.index=1,.rows={
                {.domain="room.example.org",.type=1,.hits=8,.second=1,.last=83,.reason=ROUTED,
                  .result=DIAG_REDIRECT,.title="DEMO00001",.destination="192.168.1.50",.source="DEMO00001 / Local game server"},
                {.domain="example.playstation.net",.type=1,.hits=3,.second=4,.last=76,.reason=NETWORK,.result=DIAG_DENIED},
                {.domain="session.example.org",.type=28,.hits=2,.second=6,.result=DIAG_EMPTY_ANSWER},
                {.domain="stats.example.org",.type=1,.hits=2,.second=8,.result=DIAG_DENIED,.reason=IMPORTED,.source="Global list 1  /  ID 1"},
                {.domain="fuk01.ps5.update.playstation.net",.type=1,.hits=1,.second=10,.result=DIAG_DENIED,.reason=UPDATES}}};
        first++;
    }
    if(argc>1 && (!strcmp(argv[1],"conflict") || !strcmp(argv[1],"partial") || !strcmp(argv[1],"denied"))) {
        Status state=u.live;
        state.used=state.count=state.blocked=0;
        state.dns4_error=!strcmp(argv[1],"partial")?0:!strcmp(argv[1],"denied")?EACCES:EADDRINUSE;
        state.dns6_error=!strcmp(argv[1],"denied")?EPERM:EADDRINUSE;
        refresh_activity(&u,&state);
        first++;
    }
    for(int i=first;i<argc;i++)step(&u,atoi(argv[i]));
    int w=1920,h=1080;
    const char *size=getenv("NB_SCREEN");
    if(size && sscanf(size,"%dx%d",&w,&h)!=2) return 1;
    static uint8_t bytes[NB_IPC_MAX_PAYLOAD];
    static nb_view_state view;
    nb_ipc_writer writer={bytes,sizeof bytes,0};
    if(!nb_state_export(&writer,&u)) return 1;
    nb_ipc_reader reader={bytes,writer.pos,0};
    if(!nb_state_decode(&reader,&view) || !render_size(w,h)) return 1;
    bool waiting=argc>1 && !strcmp(argv[1],"waiting");
    bool mismatch=argc>1 && !strcmp(argv[1],"mismatch");
    LinkStatus status={.issue=mismatch?LINK_REJECTED:LINK_REFUSED,
                       .detail="Connect / connection refused (error 61)"};
    const uint32_t *pixels=argc>1 && !strcmp(argv[1],"close") ?
        render_close_guide() : render_view(waiting || mismatch?NULL:&view,&status);
    if(!pixels) return 1;
    printf("P6\n%d %d\n255\n",w,h);
    for(int i=0;i<w*h;i++) {
        uint32_t v=pixels[i];
        putchar((v>>16)&255);putchar((v>>8)&255);putchar(v&255);
    }
    render_free();
    return 0;
}
