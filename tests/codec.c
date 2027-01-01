#include "state_decode.h"
#include <assert.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

static unsigned char payload[NB_IPC_MAX_PAYLOAD];
static nb_view_state view;
static void check(nb_transport *io,uint32_t id,unsigned char key,int dialog) {
    nb_ipc_header h;
    assert(nb_request(io,id,key,payload,sizeof payload,&h));
    assert(h.kind==NB_IPC_STATE);
    nb_ipc_reader r={payload,h.length,0};
    assert(nb_state_decode(&r,&view) && view.dialog==dialog);
}
static void wait_page(nb_transport *io,uint32_t *seq) {
    for(int tries=0;tries<200 && view.apps.loading;tries++) {
        struct timespec delay={.tv_nsec=20000000};
        nanosleep(&delay,NULL);
        nb_ipc_header h;
        assert(nb_request(io,(*seq)++,NONE,payload,sizeof payload,&h));
        if(h.kind==NB_IPC_UNCHANGED) continue;
        assert(h.kind==NB_IPC_STATE);
        nb_ipc_reader r={payload,h.length,0};
        assert(nb_state_decode(&r,&view) && view.dialog==APP_PICKER);
    }
    assert(!view.apps.loading);
}
static int catalog_client(bool offline) {
    nb_transport io={.fd=-1};
    assert(nb_connect(&io));
    unsigned seq=1;
    check(&io,seq++,NONE,NORMAL);
    assert(view.cfg.presets==7);
    check(&io,seq++,PREV,NORMAL);
    check(&io,seq++,ACCEPT,APP_PICKER);
    wait_page(&io,&seq);
    const AppPage *a=&view.apps;
    assert(a->flags&FROM_DISK);
    if(offline) {
        assert(!(a->flags&FROM_API) && a->total==2 && a->tiles[0].icon);
        check(&io,seq++,SQUARE,TYPING);
        assert(view.action==SET_LABEL);
        close(io.fd);return 0;
    }
    assert((a->flags&FROM_API) && a->total==13 && a->shown==10);
    assert(!strcmp(a->tiles[0].name,"Alpha \"Test\"") && !strcmp(a->tiles[0].id,"DEMO00000"));
    assert(a->tiles[0].icon && a->tiles[0].rgb[0]==76 && a->tiles[0].rgb[1]==130);
    assert(!a->tiles[1].icon && a->tiles[2].icon && !a->tiles[3].icon);
    check(&io,seq++,NEXT,APP_PICKER);
    wait_page(&io,&seq);
    assert(a->first==10 && a->shown==3 && !strcmp(a->tiles[2].name,"Zebra Video") && a->tiles[2].icon);
    check(&io,seq++,RIGHT,APP_PICKER);
    check(&io,seq++,RIGHT,APP_PICKER);
    check(&io,seq++,ACCEPT,EDIT_PROFILE);
    assert(!strcmp(view.draft.title,"NPXS00005") && !strcmp(view.draft.name,"Zebra Video"));
    assert(!view.cfg.np && view.edit_row==1);
    check(&io,seq++,LEFT,EDIT_PROFILE);
    assert(view.draft.mode==DENY_DNS);
    check(&io,seq++,OPTIONS,NORMAL);
    assert(view.cfg.np==1 && view.cfg.profiles[0].mode==DENY_DNS);
    check(&io,seq++,OPTIONS,APP_PICKER);
    wait_page(&io,&seq);
    check(&io,seq++,NEXT,APP_PICKER);
    wait_page(&io,&seq);
    check(&io,seq++,RIGHT,APP_PICKER);
    check(&io,seq++,RIGHT,APP_PICKER);
    check(&io,seq++,ACCEPT,EDIT_PROFILE);
    assert(view.row==1 && view.draft.mode==DENY_DNS);
    check(&io,seq++,BACK,NORMAL);
    check(&io,seq++,PREV,NORMAL);
    check(&io,seq++,OPTIONS,DIAGNOSTICS);
    check(&io,seq++,SQUARE,APP_PICKER);
    wait_page(&io,&seq);
    check(&io,seq++,ACCEPT,DIAGNOSTICS);
    assert(!strcmp(view.diag.target,"DEMO00000"));
    check(&io,seq++,BACK,NORMAL);
    check(&io,seq++,PREV,NORMAL);
    check(&io,seq++,PREV,NORMAL);
    check(&io,seq++,OPTIONS,ROUTE_LIST);
    check(&io,seq++,ACCEPT,ROUTE_EDIT);
    for(int i=0;i<3;i++) check(&io,seq++,DOWN,ROUTE_EDIT);
    check(&io,seq++,ACCEPT,APP_PICKER);
    wait_page(&io,&seq);
    check(&io,seq++,ACCEPT,ROUTE_EDIT);
    assert(!strcmp(view.routing.draft.title,"DEMO00000") && view.cfg.routes.count==0);
    close(io.fd);
    return 0;
}
int main(int argc,char **argv) {
    if(argc==2 && !strcmp(argv[1],"timer")) {
        nb_transport io={.fd=-1};
        assert(nb_connect(&io));
        unsigned seq=1;
        check(&io,seq++,NONE,NORMAL);
        for(unsigned i=0;i<3;i++) check(&io,seq++,NEXT,NORMAL);
        assert(view.tab==LOG && view.live.used && !strcmp(view.live.events[0].domain,"play.example.org"));
        check(&io,seq++,ACCEPT,INSPECT);
        check(&io,seq++,TRIANGLE,INSPECT);
        check(&io,seq++,ACCEPT,NORMAL);
        assert(view.tools.timers==1 && view.cfg.nr==1 && !view.cfg.rules[0].allow);
        close(io.fd);return 0;
    }
    if(argc==2 && !strcmp(argv[1],"backup")) {
        nb_transport io={.fd=-1};
        assert(nb_connect(&io));
        unsigned seq=1;
        check(&io,seq++,NONE,NORMAL);
        check(&io,seq++,SQUARE,TOOLS);
        for(int i=0;i<BACKUP_SETTINGS;i++) check(&io,seq++,DOWN,TOOLS);
        check(&io,seq++,ACCEPT,TOOL_CONFIRM);
        check(&io,seq++,ACCEPT,TOOL_WORK);
        check(&io,seq++,NONE,TOOLS);
        assert(strstr(view.message,"Backup saved"));
        check(&io,seq++,UP,TOOLS);check(&io,seq++,UP,TOOLS);
        check(&io,seq++,ACCEPT,TOOLS);assert(view.cfg.quiet);
        for(int i=0;i<3;i++) check(&io,seq++,DOWN,TOOLS);
        check(&io,seq++,ACCEPT,TOOL_CONFIRM);
        check(&io,seq++,ACCEPT,TOOL_WORK);
        check(&io,seq++,NONE,TOOLS);
        assert(!view.tools.timers && !view.cfg.quiet && strstr(view.message,"Settings restored"));
        close(io.fd);return 0;
    }
    if(argc==2 && (!strcmp(argv[1],"no-traffic") || !strcmp(argv[1],"real-traffic"))) {
        unsigned expected=!strcmp(argv[1],"real-traffic");
        nb_transport io={.fd=-1};
        assert(nb_connect(&io));
        check(&io,1,NONE,NORMAL);
        assert(view.live.count==expected && view.live.blocked==expected && view.live.used==expected);
        assert(!strcmp(view.live.foreground,"DEMO00001"));
        assert(view.live.games[0].queries==expected && view.live.games[0].denied==expected);
        assert(!view.live.failed && !view.live.games[0].routed);
        assert(strstr(view.tools.health,"Answer in") && strstr(view.tools.filtering,"Blocked update.playstation.net"));
        if(expected) assert(!strcmp(view.live.events[0].domain,"update.playstation.net"));
        for(unsigned id=2;id<=4;id++) check(&io,id,NEXT,NORMAL);
        check(&io,5,OPTIONS,DIAGNOSTICS);
        assert(view.diag.mode==DIAG_RUNNING && view.diag.total==expected && view.diag.blocked==expected);
        if(expected) {
            assert(view.diag.shown==1 && view.diag.rows[0].reason==UPDATES);
            check(&io,6,TRIANGLE,DIAGNOSTICS);
            check(&io,7,SQUARE,DIAGNOSTICS);
            check(&io,8,ACCEPT,DIAGNOSTICS);
            check(&io,9,TRIANGLE,DIAGNOSTICS);
            assert(view.diag.mode==DIAG_RUNNING && !view.diag.total);
        }
        close(io.fd);return 0;
    }
    if(argc==2 && !strcmp(argv[1],"health")) {
        nb_transport io={.fd=-1};
        assert(nb_connect(&io));
        check(&io,1,NONE,NORMAL);
        unsigned seq=2;
        for(;seq<120 && !*view.live.foreground;seq++) {
            struct timespec delay={.tv_nsec=25000000};
            nanosleep(&delay,NULL);
            nb_ipc_header h;
            assert(nb_request(&io,seq,NONE,payload,sizeof payload,&h));
            if(h.kind==NB_IPC_UNCHANGED) continue;
            nb_ipc_reader r={payload,h.length,0};
            assert(h.kind==NB_IPC_STATE && nb_state_decode(&r,&view));
        }
        assert(!strcmp(view.live.foreground,"DEMO00001"));
        check(&io,seq++,SQUARE,TOOLS);
        check(&io,seq++,ACCEPT,TOOLS);
        for(unsigned stop=seq+200;seq<stop && !*view.tools.filtering;seq++) {
            struct timespec delay={.tv_nsec=20000000};
            nanosleep(&delay,NULL);
            nb_ipc_header h;
            assert(nb_request(&io,seq,NONE,payload,sizeof payload,&h));
            if(h.kind==NB_IPC_UNCHANGED) continue;
            nb_ipc_reader r={payload,h.length,0};
            assert(h.kind==NB_IPC_STATE && nb_state_decode(&r,&view));
        }
        assert(strstr(view.tools.health,"Answer in") && strstr(view.tools.filtering,"Blocked update.playstation.net"));
        close(io.fd);
        puts("PASS controller health check, upstream address, latency and local DNS filtering");
        return 0;
    }
    if(argc==2 && !strcmp(argv[1],"catalog")) return catalog_client(false);
    if(argc==2 && !strcmp(argv[1],"offline")) return catalog_client(true);
    if(argc==2 && (!strcmp(argv[1],"start") || !strcmp(argv[1],"report") || !strcmp(argv[1],"upstream") || !strcmp(argv[1],"routes"))) {
        nb_transport io={.fd=-1};
        assert(nb_connect(&io));
        check(&io,1,NONE,NORMAL);
        for(unsigned id=2;id<=4;id++) check(&io,id,NEXT,NORMAL);
        check(&io,5,OPTIONS,DIAGNOSTICS);
        if(!strcmp(argv[1],"start")) {
            assert(view.diag.mode==DIAG_IDLE);
            check(&io,6,TRIANGLE,DIAGNOSTICS);
            assert(view.diag.mode==DIAG_RUNNING);
        } else if(!strcmp(argv[1],"routes")) {
            check(&io,6,TRIANGLE,DIAGNOSTICS);
            const DiagPage *p=&view.diag;
            assert(p->total==5 && p->errors==2 && p->blocked==1 && p->shown==5);
            assert(p->rows[0].result==DIAG_REDIRECT && !strcmp(p->rows[0].destination,"192.168.1.9"));
            assert(p->rows[1].result==DIAG_SUPPRESSED && p->rows[2].result==DIAG_SUPPRESSED);
            assert(!strcmp(p->rows[3].destination,"fd00::8") && p->rows[4].result==DIAG_DENIED);
            check(&io,7,ACCEPT,LOOKUP_MENU);
            check(&io,8,DOWN,LOOKUP_MENU);
            check(&io,9,ACCEPT,LOOKUP_MENU);
            assert(strstr(view.routing.info,"192.0.2.55"));
            check(&io,10,UP,LOOKUP_MENU);
            check(&io,11,ACCEPT,ROUTE_EDIT);
            assert(!strcmp(view.routing.draft.domain,"room.example.org") && view.routing.slot==1);
            puts("PASS live redirected diagnostics, address details and existing rule selection");
        } else if(!strcmp(argv[1],"upstream")) {
            check(&io,6,TRIANGLE,DIAGNOSTICS);
            const DiagPage *p=&view.diag;
            assert(p->mode==DIAG_STOPPED && p->total==6 && !p->blocked && p->errors==5 && p->matches==6);
            assert(p->rows[0].result==DIAG_ANSWER && p->rows[1].result==DIAG_DNS_RCODE && p->rows[1].rcode==3);
            assert(p->rows[2].result==DIAG_DNS_RCODE && p->rows[2].rcode==2);
            assert(p->rows[3].result==DIAG_EMPTY_ANSWER && p->rows[4].result==DIAG_TRUNCATED);
            check(&io,7,RIGHT,DIAGNOSTICS);
            assert(p->matches==5 && p->rows[4].result==DIAG_TIMEOUT);
            puts("PASS diagnostics upstream DNS answer, NXDOMAIN, SERVFAIL, empty, truncated and timeout");
        } else {
            assert(view.diag.mode==DIAG_RUNNING);
            check(&io,6,TRIANGLE,DIAGNOSTICS);
            assert(view.diag.mode==DIAG_STOPPED && view.diag.total==3 &&
                   view.diag.blocked==3 && !view.diag.errors && view.diag.shown==2);
            assert(view.diag.rows[0].reason==UPDATES && view.diag.rows[0].hits==2);
            assert(view.diag.rows[1].reason==IMPORTED && strstr(view.diag.rows[1].source,"Global list 1"));
            check(&io,7,SQUARE,DIAGNOSTICS);
            assert(view.diag.confirm);
            check(&io,8,ACCEPT,DIAGNOSTICS);
            assert(view.diag.mode==DIAG_IDLE && view.diag.total==0);
            puts("PASS IPv4 and IPv6 diagnostics while dashboard disconnected, reconnect, inspect and clear");
        }
        close(io.fd);
        return 0;
    }
    if(argc==2 && !strcmp(argv[1],"session")) {
        nb_transport io={.fd=-1};
        assert(nb_connect(&io));
        check(&io,1,NONE,NORMAL);
        check(&io,2,NEXT,NORMAL);
        assert(view.tab==RULES);
        check(&io,3,BACK,EXIT_APP);
        nb_ipc_header h;
        assert(nb_request(&io,4,ACCEPT,payload,sizeof payload,&h) && h.kind==NB_IPC_CLOSE);
        close(io.fd);
        puts("PASS native IPC client decoded state, switched tabs and closed");
        return 0;
    }
    int pair[2];
    assert(!socketpair(AF_UNIX,SOCK_STREAM,0,pair));
    nb_ipc_header h;
    nb_transport client={.fd=pair[0]},server={.fd=pair[1]};
    assert(nb_timeouts(&client,1) && nb_timeouts(&server,1));
    assert(nb_message(&server,NB_IPC_STATE,2,"x",1));
    assert(!nb_request(&client,1,NONE,payload,sizeof payload,&h));
    assert(nb_message(&server,NB_IPC_STATE,3,"xx",2));
    assert(!nb_request(&client,3,NONE,payload,1,&h));
    close(pair[0]);close(pair[1]);
    puts("PASS mismatched reply and oversized state rejection");
}
