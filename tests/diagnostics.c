#include "diagnostics.h"
#include "state_export.h"
#include "state_decode.h"
#include <assert.h>
#include <string.h>

static UI u;
static uint8_t bytes[NB_IPC_MAX_PAYLOAD];
static nb_view_state view;
static bool decode(void) {
    nb_ipc_writer w={bytes,sizeof bytes,0};
    assert(nb_state_export(&w,&u));
    nb_ipc_reader r={bytes,w.pos,0};
    return nb_state_decode(&r,&view);
}
static void input(int key,int64_t now) {
    step(&u,key);
    if(u.dialog==DIAGNOSTICS) diag_page(&u.diag,u.diag_action,now);
    u.diag_action=DIAG_NONE;
    assert(decode());
}
int main(void) {
    defaults(&u.cfg);
    u.cfg.np=2;
    u.cfg.profiles[1]=(Profile){"Example","DEMO00001",STANDARD,0};
    Config old=u.cfg;
    u.tab=PROFILES;u.row=2;
    input(RIGHT,0);
    assert(view.dialog==DIAGNOSTICS && !strcmp(view.diag.target,"DEMO00001"));
    input(TRIANGLE,0);
    assert(view.diag.mode==DIAG_ARMED);
    input(NONE,300000);
    assert(view.diag.mode==DIAG_STOPPED && !view.diag.total);
    input(SQUARE,300001);input(ACCEPT,300002);input(BACK,300003);
    assert(view.tab==PROFILES && view.row==2);
    u.tab=LOG;u.row=0;
    input(OPTIONS,0);
    assert(u.dialog==DIAGNOSTICS && !diag_ticket("",0));
    input(LEFT,1);
    assert(!strcmp(view.diag.target,"DEMO00001"));
    input(TRIANGLE,10);
    assert(diag_watches(10));
    assert(!diag_ticket("DEMO00002",11) && !diag_ticket("",12));
    uint32_t first=diag_ticket("DEMO00001",20);
    assert(first);
    DiagRow row={.domain="room.example.org",.title="DEMO00001",.type=1,.reason=NETWORK,.result=DIAG_DENIED};
    diag_record(first,&row,1100);
    diag_record(first,&row,2200);
    input(BACK,2210);
    assert(view.dialog==NORMAL && !view.diag.total);
    row.reason=PASS; row.result=DIAG_ANSWER;
    diag_record(first,&row,3000);
    row.result=DIAG_DNS_RCODE; row.rcode=3;
    diag_record(first,&row,4000);
    input(OPTIONS,4010);
    assert(view.diag.total==4 && view.diag.blocked==2 && view.diag.errors==1 && view.diag.psn==2);
    assert(view.diag.rows[0].hits==2 && view.diag.rows[0].second==1);
    input(RIGHT,4011);
    input(DOWN,4012);
    assert(view.diag.matches==2 && view.diag.index==1 && view.diag.rows[1].rcode==3);
    diag_record(first,&row,300020);
    input(NONE,300100);
    assert(!diag_watches(300100));
    assert(view.diag.mode==DIAG_STOPPED && view.diag.elapsed==300 && view.diag.total==4);
    u.diag.index=2;assert(!decode());u.diag.index=1;
    u.diag.shown=1;assert(!decode());u.diag.shown=2;
    u.diag.rows[1].result=100;assert(!decode());
    input(SQUARE,300101);
    input(BACK,300102);
    assert(!view.diag.confirm && view.diag.total==4);
    input(SQUARE,300103);
    input(ACCEPT,300104);
    assert(!view.diag.total && !view.diag.target[0]);
    input(TRIANGLE,300105);
    uint32_t next=diag_ticket("",300106);
    assert(next && next!=first);
    diag_record(first,&row,300106);
    row.result=DIAG_ANSWER;row.rcode=0;
    for(unsigned i=0;i<=DIAG_CAPACITY;i++) {
        snprintf(row.domain,NAME,"host%u.example.org",i);
        diag_record(next,&row,300110+i);
    }
    row.reason=PERSONAL;row.result=DIAG_DENIED;
    strcpy(row.source,"example.org");
    diag_record(next,&row,301001);
    input(TRIANGLE,301002);
    assert(!diag_ticket("",301003));
    assert(view.diag.mode==DIAG_STOPPED && view.diag.total==DIAG_CAPACITY+2 &&
           view.diag.matches==DIAG_CAPACITY && view.diag.omitted==2);
    for(unsigned i=0;i<DIAG_CAPACITY;i++) input(DOWN,301005);
    assert(view.diag.index==DIAG_CAPACITY-1 && view.diag.shown==3);
    input(LEFT,301006);
    assert(view.diag.matches==1 && !strcmp(view.diag.rows[0].source,"example.org"));
    assert(!memcmp(&old,&u.cfg,sizeof old));
    Policy p={.cfg=old};
    p.cfg.rules[0]=(Rule){"example.org",false};
    p.cfg.nr=1;
    assert(explain_decision(&p,"a.example.org",0,row.source)==PERSONAL && !strcmp(row.source,"example.org"));
    p.cfg.profiles[1].mode=DENY_DNS;
    assert(explain_decision(&p,"test.example.com",2,row.source)==SESSION_BLOCK && strstr(row.source,"Example"));
    puts("PASS diagnostics scope, expiry, generation, grouping, capacity, UI and state validation");
}
