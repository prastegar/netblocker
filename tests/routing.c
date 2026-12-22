#include "routing.h"
#include "state_export.h"
#include "state_decode.h"
#include <assert.h>
#include <string.h>
#include <unistd.h>
#include <stdlib.h>

static UI u;
static nb_view_state view;
static unsigned char buf[NB_IPC_MAX_PAYLOAD];
static bool decode(void) {
    nb_ipc_writer w={buf,sizeof buf,0};
    if(!nb_state_export(&w,&u)) return false;
    nb_ipc_reader r={buf,w.pos,0};
    return nb_state_decode(&r,&view);
}
static void key(int k) {step(&u,k);assert(decode());}
static void enter(const char *s) {
    while(*s) type_char(&u,*s++);
    key(OPTIONS);
}
static void engine(void) {
    Config c;defaults(&c);
    Routing *s=&c.routes;
    assert(route_ip("192.168.10.1",4) && route_ip("fd00::8",6) && route_ip("2001:db8::1",6));
    const char *bad[]={"127.0.0.1","0.0.0.0","224.1.1.1","::1","ff02::1","fe80::1",
        "::ffff:127.0.0.1","169.254.169.254","1.2.3.4:80","::","foo","https://example.org"};
    for(unsigned i=0;i<sizeof bad/sizeof *bad;i++) assert(!route_ip(bad[i],0));
    Route out,a={.domain="example.org",.v4="192.168.1.1",.children=1,.enabled=1};
    Route b={.domain="a.example.org",.v4="192.168.1.2",.enabled=1};
    Route d=a;strcpy(d.title,"DEMO00001");strcpy(d.v4,"192.168.1.3");
    Route e=b;strcpy(e.title,d.title);strcpy(e.v4,"192.168.1.4");
    s->items[0]=e;s->items[1]=d;s->items[2]=b;s->items[3]=a;s->count=4;
    assert(routing_valid(s) && routing_watches(s));
    assert(!route_select(&c,"badexample.org","",1,100,&out));
    assert(route_select(&c,b.domain,"",1,100,&out) && !strcmp(out.v4,b.v4));
    assert(route_select(&c,b.domain,d.title,1,100,&out) && !strcmp(out.v4,e.v4));
    s->items[0].enabled=0;
    assert(route_select(&c,b.domain,d.title,1,100,&out) && !strcmp(out.v4,d.v4));
    s->paused=1;assert(!route_select(&c,b.domain,d.title,1,100,&out));s->paused=0;
    c.mode=OPEN;assert(!route_select(&c,b.domain,d.title,1,100,&out));c.mode=FILTER;
    Route temp=b;strcpy(temp.v4,"192.168.1.15");
    assert(trial_start(&temp,1000) && !trial_start(&a,1001));
    assert(route_select(&c,b.domain,"",1,300999,&out) && !strcmp(out.v4,temp.v4));
    assert(route_select(&c,b.domain,"",1,301000,&out) && !strcmp(out.v4,b.v4));
    assert(!trial_read(NULL,301001));
    strcpy(temp.domain,"x.update.playstation.net");assert(route_problem(&temp));
    strcpy(temp.domain,"accounts.google.com");assert(route_problem(&temp));
    strcpy(temp.domain,"paypal.com");assert(route_problem(&temp));
    s->items[4]=a;s->count++;assert(!routing_valid(s));s->count--;
    assert(routes_export(s) && !rename(ROUTE_OUT,ROUTE_IN));
    Routing copy={0};
    assert(routes_import(&copy) && copy.count==4 && !copy.items[3].enabled);
    Routing old=copy;assert(!routes_import(&copy) && !memcmp(&old,&copy,sizeof old));
    FILE *f=fopen(ROUTE_IN,"w");assert(f);
    fputs("redirect 1 0 - test.example.com 192.168.1.1 -\nredirect 1 0 - playstation.net 192.168.1.2 -\n",f);
    fclose(f);assert(!routes_import(&copy) && !memcmp(&old,&copy,sizeof old));
    strcpy(s->custom,"fd00::53");assert(save_config(&c));
    Config loaded;assert(read_config(&loaded,STATE) && loaded.routes.count==4);
    assert(!strcmp(resolver_ip(&loaded),"fd00::53") && route_same(&loaded.routes.items[2],&b));
    remove(STATE);
}
int main(void) {
    char dir[]="build/routing-XXXXXX";
    assert(mkdtemp(dir) && !chdir(dir) && init_dirs());
    engine();
    defaults(&u.cfg);
    key(NEXT);key(OPTIONS);assert(view.dialog==ROUTE_LIST);
    key(ACCEPT);key(ACCEPT);enter("Demo.Example.org.");
    assert(view.dialog==ROUTE_EDIT && view.routing.field==IPV4_FIELD);
    key(ACCEPT);enter("192.168.1.45");
    key(DOWN);key(ACCEPT);key(SQUARE);enter("demo00001");
    key(ACCEPT);enter("Private server");
    key(TRIANGLE);assert(view.dialog==ROUTE_REVIEW && !u.cfg.routes.count);
    key(ACCEPT);assert(trial_read(NULL,route_clock()) && !u.cfg.routes.count && access(STATE,F_OK));
    key(TRIANGLE);assert(view.dialog==ROUTE_EDIT && !strcmp(view.routing.draft.name,"Private server"));
    key(BACK);key(ACCEPT);assert(!trial_read(NULL,route_clock()));
    key(BACK);key(OPTIONS);key(ACCEPT);key(ACCEPT);enter("demo.example.org");
    key(ACCEPT);enter("192.168.1.45");
    key(OPTIONS);assert(!u.cfg.routes.count);
    key(BACK);key(OPTIONS);key(ACCEPT);assert(view.cfg.routes.count==1 && view.dialog==ROUTE_LIST);
    key(OPTIONS);key(ACCEPT);assert(view.cfg.routes.paused);
    key(OPTIONS);key(ACCEPT);assert(!view.cfg.routes.paused);
    key(BACK);key(NEXT);key(NEXT);key(OPTIONS);
    u.diag=(DiagPage){.mode=DIAG_STOPPED,.total=1,.matches=1,.shown=1,
        .rows={{.domain="test.example.org",.title="DEMO00001",.type=1,.hits=1}}};
    key(ACCEPT);assert(view.dialog==LOOKUP_MENU);key(ACCEPT);
    assert(view.dialog==ROUTE_EDIT && !strcmp(view.routing.draft.domain,"test.example.org"));
    assert(!strcmp(view.routing.draft.title,"DEMO00001"));
    key(ACCEPT);enter("10.0.0.1");key(OPTIONS);key(ACCEPT);
    assert(view.cfg.routes.count==2 && !strcmp(view.cfg.routes.items[1].title,"DEMO00001"));
    key(SQUARE);key(ACCEPT);assert(view.cfg.routes.count==1);
    u.routing.cursor=UPSTREAM_DNS;key(ACCEPT);enter("192.168.1.53");
    assert(view.dialog==ROUTE_REVIEW && !*u.cfg.routes.custom);key(ACCEPT);
    assert(!strcmp(view.cfg.routes.custom,"192.168.1.53"));
    u.routing.cursor=MAX_ROUTES+FIRST_ROUTE;assert(!decode());
    u.routing.cursor=0;u.routing.command=999;assert(!decode());
    puts("PASS routing engine, protected names, conflicts, trial rollback, file format, controller workflows and IPC");
}
