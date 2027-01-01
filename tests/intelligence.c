#include "maintenance.h"
#include "backup.h"
#include "routing.h"
#include <assert.h>
#include <curl/curl.h>
#include <string.h>
#include <unistd.h>
static UI ui;
static Config config;
static void check_activity(void) {
    defaults(&ui.cfg);
    ui.tab=LOG;
    Status raw={.used=10,.count=10};
    for(unsigned i=0;i<raw.used;i++) {
        Event *e=raw.events+i;
        strcpy(e->game,i==9?"TEST00002":"TEST00001");
        strcpy(e->domain,i<3?"one.example.org":"two.example.org");
        e->reason=i==8?UPDATES:IMPORTED;e->hits=1;
    }
    assert(refresh_activity(&ui,&raw) && ui.live.used==10);
    step(&ui,SQUARE);assert(ui.dialog==TYPING && ui.action==SEARCH_LOG);
    strcpy(ui.input,"OnE.");step(&ui,OPTIONS);
    assert(refresh_activity(&ui,&raw) && ui.live.used==3);
    ui.cfg.np=1;ui.cfg.profiles[0]=(Profile){"Racing game","TEST00001",STANDARD,0};
    strcpy(ui.tools.search,"RACING G");
    assert(refresh_activity(&ui,&raw) && ui.live.used==9);
    step(&ui,LEFT);step(&ui,TRIANGLE);
    assert(refresh_activity(&ui,&raw) && ui.live.used==2);
    assert(ui.live.events[0].hits==5 && ui.live.events[1].hits==3);
    step(&ui,ACCEPT);assert(ui.dialog==INSPECT && ui.col==2);
    step(&ui,TRIANGLE);step(&ui,ACCEPT);
    assert(timed_left("two.example.org",route_clock())>890);
    assert(!timed_left("sub.two.example.org",route_clock()));
    timed_clear();
    ui.cfg.rules[0]=(Rule){"example.org",false};ui.cfg.nr=1;
    ui.cfg.np=1;ui.cfg.profiles[0]=(Profile){"Private","TEST00001",DENY_DNS,0};
    Policy *p=compile_policy(&ui.cfg);
    assert(p);
    for(unsigned min=5;min<=30;min=min==5?15:min+15) {
        int64_t now=route_clock();
        assert(timed_set("two.example.org",min,now));
        assert(decide(p,"two.example.org")==EXCEPTION && decide(p,"sub.two.example.org")==PERSONAL);
        assert(session_decide(p,"two.example.org",1)==SESSION_BLOCK);
        p->cfg.mode=LOCK;assert(decide(p,"two.example.org")==LOCKED);p->cfg.mode=FILTER;
        assert(timed_left("two.example.org",now+min*60000-1)==1);
        assert(timed_left("two.example.org",now+min*60000)==0);
    }
    timed_clear();release_policy(p);
    puts("PASS search, title grouping, three durations, exact exceptions and lockdown");
}
static void check_restore(void) {
    defaults(&config);
    config.quiet=1;config.refresh=2;config.resolver=2;config.presets=1;
    config.rules[0]=(Rule){"music.example.org",true};config.nr=1;
    config.routes.count=1;
    config.routes.items[0]=(Route){.domain="game.example.org",.v4="192.168.1.50",.enabled=1};
    unsigned skip;
    char data[]="block.example.org\n";
    assert(import_list(&config,"local.txt",false,data,-1,&skip));
    config.lists[0].enabled=false;
    config.np=1;config.profiles[0]=(Profile){"Game","TEST00001",DENY_LIST,1};
    assert(save_config(&config) && backup_export(&config,true));
    char path[128];cache_path(path,config.lists[0].id);
    assert(!unlink(path));defaults(&config);
    bool opt=false;
    assert(backup_restore(&config,&opt) && opt && config.quiet && config.refresh==2);
    assert(config.resolver==2 && config.nr==1 && config.presets==1 && config.routes.count==1);
    assert(!strcmp(config.routes.items[0].v4,"192.168.1.50"));
    Policy *p=compile_policy(&config);assert(p);
    assert(session_decide(p,"block.example.org",1)==SESSION_BLOCK && decide(p,"block.example.org")==PASS);
    release_policy(p);
    FILE *f=fopen(BACKUP_PATH,"r+b");assert(f && !fseek(f,-1,SEEK_END));
    int last=fgetc(f);assert(last>=0 && !fseek(f,-1,SEEK_END));
    fputc(last^1,f);fclose(f);
    unsigned rev=config.revision;
    assert(!backup_restore(&config,&opt) && read_config(&config,STATE) && config.revision==rev);
    p=compile_policy(&config);assert(p);release_policy(p);
    puts("PASS portable backup, profile-only cache, routes, preferences and rejection of damaged data");
}
static void finish_refresh(int64_t now,time_t wall) {
    for(unsigned i=0;i<400;i++) {
        maintenance_tick(&ui,now,wall);
        if(strstr(ui.tools.schedule,"Last refresh")) return;
        struct timespec delay={.tv_nsec=10000000};
        nanosleep(&delay,NULL);
    }
    assert(0);
}
static void check_refresh(void) {
    unsigned skip;
    char data[]="stale.example.org\n";
    assert(import_list(&config,"https://lists.example.org/good",true,data,-1,&skip));
    config.refresh=1;assert(save_config(&config));
    memset(&ui,0,sizeof ui);ui.cfg=config;
    unsigned local=config.lists[0].id;
    time_t wall=1720000000;
    maintenance_tick(NULL,10,wall);
    finish_refresh(20,wall);
    assert(ui.cfg.lists[0].id==local && ui.cfg.lists[1].id!=config.lists[1].id);
    Policy *p=compile_policy(&ui.cfg);assert(p && decide(p,"ads.example.org")==IMPORTED);
    release_policy(p);
    unsigned id=ui.cfg.lists[1].id;
    maintenance_tick(&ui,40000,wall+20000);
    assert(strstr(ui.tools.schedule,"Last refresh") && ui.cfg.lists[1].id==id);
    strcpy(ui.cfg.lists[1].source,"https://lists.example.org/html");
    assert(save_config(&ui.cfg));
    maintenance_tick(&ui,90000,wall+21600);
    assert(strstr(ui.tools.schedule,"Refreshing"));
    finish_refresh(90050,wall+21600);
    assert(strstr(ui.tools.schedule,"1 failed") && ui.cfg.lists[1].id==id);
    step(&ui,SQUARE);assert(ui.dialog==TOOLS);
    step(&ui,DOWN);step(&ui,LEFT);step(&ui,DOWN);step(&ui,ACCEPT);
    assert(read_config(&config,STATE) && !config.refresh && !config.quiet);
    maintenance_stop();
    puts("PASS scheduled HTTPS refresh, interval, local file exclusion, failure retention and controller preferences");
}
static void check_health(void) {
    defaults(&ui.cfg);
    ui.live.revision=ui.cfg.revision;
    HealthReport report={.revision=ui.cfg.revision,.completed=4500};
    strcpy(report.resolver,resolver_ip(&ui.cfg));
    assert(health_current(&report,&ui,4500));
    assert(!health_current(&report,&ui,4499));
    assert(health_current(&report,&ui,304499));
    assert(!health_current(&report,&ui,304500));
    report.dns4_error=1;
    assert(!health_current(&report,&ui,4501));
    report.dns4_error=0;
    report.session++;
    assert(!health_current(&report,&ui,4501));
    report.session--;
    report.revision++;
    assert(!health_current(&report,&ui,4501));
    report.revision--;
    report.resolver[0]=0;
    assert(!health_current(&report,&ui,4501));
    char a[128],b[128];
    report.upstream.outcome=HEALTH_SKIPPED;
    health_text(&report,a,b);
    assert(strstr(a,"skipped") && strstr(b,"skipped"));
    report.upstream.outcome=HEALTH_INVALID;
    report.local.outcome=HEALTH_TIMEOUT;
    health_text(&report,a,b);
    assert(strstr(a,"Invalid") && strstr(b,"timed out"));
    report.upstream.outcome=HEALTH_TIMEOUT;
    report.local.outcome=HEALTH_UNAVAILABLE;
    health_text(&report,a,b);
    assert(strstr(a,"timed out") && strstr(b,"unavailable"));
}
int main(void) {
    assert(!curl_global_init(CURL_GLOBAL_DEFAULT) && init_dirs());
    check_health();check_activity();check_restore();check_refresh();
    curl_global_cleanup();
    return 0;
}
