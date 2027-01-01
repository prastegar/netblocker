#include "maintenance.h"
#include "backup.h"
#include "routing.h"
#include <pthread.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define STAMP ROOT "/list-refresh.txt"
static atomic_bool cancelled;
static bool stopping(void) {return atomic_load(&cancelled);}

// The dashboard thread is the sole writer of the manifest and cache. The
// transfer worker only fetches one HTTPS file into a bounded private buffer.
static struct {
    pthread_t thread;
    atomic_bool done;
    bool started,cycle;
    unsigned index,interval,saved,failed;
    int64_t next;
    time_t last;
    List list;
    char *bytes;
    char summary[128];
} lists;
static struct {
    pthread_t thread;
    atomic_bool done;
    bool started;
    Config cfg;
    Status live;
    HealthReport report;
    bool available;
} health;
static void *check(void *unused) {
    (void)unused;
    health_check(&health.cfg,&health.live,&health.report);
    atomic_store(&health.done,true);
    return NULL;
}
static void *download(void *unused) {
    (void)unused;
    char error[128];
    lists.bytes=fetch_list_interruptible(lists.list.source,true,error,sizeof error,stopping);
    atomic_store(&lists.done,true);
    return NULL;
}
static void finish_cycle(int64_t now,time_t wall) {
    lists.cycle=false;
    snprintf(lists.summary,sizeof lists.summary,"Last refresh    /    %u saved    /    %u failed",lists.saved,lists.failed);
    if(lists.failed) {lists.next=now+1800000;return;}
    lists.last=wall;
    FILE *f=fopen(STAMP ".tmp","w");
    if(f) {
        bool ok=fprintf(f,"%lld\n",(long long)wall)>0;
        if(fclose(f) || !ok || rename(STAMP ".tmp",STAMP)) unlink(STAMP ".tmp");
    }
    lists.next=now+30000;
}
static bool install_list(UI *u,Config *c) {
    if(!lists.bytes || lists.index>=c->nl || !c->refresh ||
       c->lists[lists.index].id!=lists.list.id ||
       strcmp(c->lists[lists.index].source,lists.list.source) ||
       (u && (u->damaged || c->revision!=u->cfg.revision))) return false;
    Config next=*c;
    unsigned skipped;
    if(!import_list(&next,lists.list.source,true,lists.bytes,(int)lists.index,&skipped)) return false;
    if(!save_config(&next)) {prune_cache(&next,c);return false;}
    prune_cache(c,&next);
    *c=next;
    if(u) u->cfg=next;
    lists.saved++;
    return true;
}
static bool schedule(UI *u,int64_t now,time_t wall) {
    static const unsigned hours[]={0,6,24,168};
    if(lists.started && !atomic_load(&lists.done)) return false;
    if(!lists.started && now<lists.next && (!u || u->cfg.refresh==lists.interval)) return false;
    Config current;
    bool ok=read_config(&current,STATE);
    bool changed=false;
    if(lists.started) {
        pthread_join(lists.thread,NULL);
        lists.started=false;
        if(ok && install_list(u,&current)) changed=true;
        else lists.failed++;
        free(lists.bytes);lists.bytes=NULL;
        lists.index++;
    }
    lists.next=now+30000;
    if(!ok || !current.refresh || (u && u->damaged)) {
        lists.cycle=false;lists.interval=0;
        lists.summary[0]=0;
        return changed;
    }
    if(!lists.cycle) {
        lists.interval=current.refresh;
        if(!lists.last) {
            FILE *f=fopen(STAMP,"r");
            if(f) {
                long long t;
                if(fscanf(f,"%lld",&t)==1 && t>0 && t<=wall) lists.last=(time_t)t;
                fclose(f);
            }
        }
        if(lists.last && wall>=lists.last && wall-lists.last<hours[current.refresh]*3600) return changed;
        lists.index=lists.saved=lists.failed=0;
        lists.cycle=true;
    }
    while(lists.index<current.nl && !current.lists[lists.index].remote) lists.index++;
    if(lists.index==current.nl) {
        if(lists.saved || lists.failed) finish_cycle(now,wall);
        else {lists.cycle=false;strcpy(lists.summary,"Add an HTTPS list to enable scheduled downloads.");}
        return changed;
    }
    lists.list=current.lists[lists.index];
    atomic_store(&lists.done,false);
    lists.started=pthread_create(&lists.thread,NULL,download,NULL)==0;
    if(!lists.started) {lists.failed++;finish_cycle(now,wall);}
    else snprintf(lists.summary,sizeof lists.summary,"Refreshing HTTPS list %u in the background",lists.index+1);
    return changed;
}
static void command(UI *u) {
    unsigned action=u->tool_request-1;
    u->tool_request=0;
    if(action==CHECK_DNS) {
        if(u->damaged) {notify(u,"Restore the policy before checking DNS.");return;}
        if(health.started) return;
        health.available=false;
        health.cfg=u->cfg;health.live=u->live;
        atomic_store(&health.done,false);
        health.started=pthread_create(&health.thread,NULL,check,NULL)==0;
        strcpy(u->tools.health,health.started?"Checking the resolver and local filtering...":"Could not start check.");
        u->tools.filtering[0]=0;
    } else if(action==BACKUP_SETTINGS) {
        notify(u,!u->damaged && backup_export(&u->cfg,u->updates.automatic)?
            "Backup saved to " BACKUP_PATH:"Backup failed. Check policy, cached lists and storage.");
    } else if(action==RESTORE_SETTINGS) {
        if(lists.started || u->updates.busy || u->updates.pending || health.started) {
            notify(u,"Finish active checks, downloads and pending updates first.");return;
        }
        bool opt=false;
        if(!backup_restore(&u->cfg,&opt)) {notify(u,"Missing or invalid backup. No settings changed.");return;}
        u->damaged=false;u->row=0;u->col=(int)u->cfg.mode;
        trial_stop();timed_clear();health.available=false;
        lists.next=0;lists.summary[0]=0;
        u->tools.health[0]=u->tools.filtering[0]=0;
        bool applied=opt==u->updates.automatic;
#ifdef NB_BUNDLE
        if(!applied) applied=updates_restore_preference(opt);
        updates_refresh(&u->updates);
#endif
        notify(u,applied?"Settings restored. Temporary sessions ended.":"Policy restored. Check automatic app updates separately.");
    }
}
bool maintenance_tick(UI *u,int64_t now,time_t wall) {
    atomic_store(&cancelled,false);
    bool changed=false;
    if(u && u->tool_request) {command(u);changed=true;}
    if(health.started && atomic_load(&health.done)) {
        pthread_join(health.thread,NULL);
        health.started=false;
        health.available=true;
        now=route_clock();
    }
    if(u && health.available) {
        if(!health_current(&health.report,u,now)) {
            health.available=false;
            strcpy(u->tools.health,"Previous check expired or settings changed. Run again.");
            u->tools.filtering[0]=0;
            changed=true;
        } else if(!*u->tools.filtering) {
            health_text(&health.report,u->tools.health,u->tools.filtering);
            changed=true;
        }
    }
    if(schedule(u,now,wall)) changed=true;
    if(!u) return changed;
    ToolPanel *p=&u->tools;
    if(strcmp(p->schedule,lists.summary)) {strcpy(p->schedule,lists.summary);changed=true;}
    unsigned remaining=u->dialog==INSPECT?timed_left(u->inspected.domain,now):0;
    unsigned count=timed_left(NULL,now);
    if(p->remaining!=remaining || p->timers!=count) {
        p->remaining=remaining;p->timers=count;changed=true;
    }
    return changed;
}
void maintenance_stop(void) {
    atomic_store(&cancelled,true);
    if(health.started) {pthread_join(health.thread,NULL);health.started=false;}
    if(lists.started) {
        pthread_join(lists.thread,NULL);free(lists.bytes);lists.bytes=NULL;lists.started=false;
    }
    lists.cycle=false;lists.next=0;health.available=false;
}
