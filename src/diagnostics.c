#include "diagnostics.h"
#include <pthread.h>
#include <stdatomic.h>
#include <string.h>

// The DNS worker only enters this lock during an opt-in capture. No file,
// network, policy evaluation or user interface work runs under the lock.
static pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
static atomic_uint running;
static unsigned generation;
static struct {
    int64_t start;
    uint32_t mode,elapsed,total,blocked,errors,psn,omitted,used;
    char target[TITLE];
    DiagRow rows[DIAG_CAPACITY];
} report;

static void tick(int64_t now) {
    if(report.mode!=DIAG_RUNNING && report.mode!=DIAG_ARMED) return;
    if(now<report.start) return;
    if(now-report.start>=DIAG_SECONDS*1000) {
        report.mode=DIAG_STOPPED;
        report.elapsed=DIAG_SECONDS;
        atomic_store(&running,0);
    } else {
        uint32_t elapsed=(uint32_t)((now-report.start)/1000);
        if(elapsed>report.elapsed) report.elapsed=elapsed;
    }
}
bool diag_watches(int64_t now) {
    if(!atomic_load(&running)) return false;
    pthread_mutex_lock(&lock);
    tick(now);
    bool active=(report.mode==DIAG_RUNNING || report.mode==DIAG_ARMED) && *report.target;
    pthread_mutex_unlock(&lock);
    return active;
}
uint32_t diag_ticket(const char *foreground,int64_t now) {
    unsigned current=atomic_load(&running);
    if(!current) return 0;
    pthread_mutex_lock(&lock);
    tick(now);
    unsigned id=atomic_load(&running);
    if(current!=id || now<report.start || (*report.target && strcmp(foreground,report.target))) id=0;
    if(id && report.mode==DIAG_ARMED) {
        report.mode=DIAG_RUNNING;
        report.start=now;
        report.elapsed=0;
    }
    pthread_mutex_unlock(&lock);
    return id;
}
static bool same(const DiagRow *a,const DiagRow *b) {
    return a->type==b->type && a->reason==b->reason && a->result==b->result &&
        a->rcode==b->rcode && !strcmp(a->domain,b->domain) &&
        !strcmp(a->destination,b->destination) && !strcmp(a->source,b->source) && !strcmp(a->title,b->title);
}
void diag_record(uint32_t ticket,const DiagRow *row,int64_t now) {
    if(!ticket) return;
    pthread_mutex_lock(&lock);
    tick(now);
    if(ticket!=atomic_load(&running)) goto done;
    report.total++;
    if(row->result==DIAG_DENIED) {
        report.blocked++;
        if(row->reason==NETWORK) report.psn++;
    } else if(row->result!=DIAG_ANSWER && row->result!=DIAG_REDIRECT) report.errors++;
    for(unsigned i=0;i<report.used;i++) {
        if(same(&report.rows[i],row)) {
            report.rows[i].hits++;
            report.rows[i].last=report.elapsed;
            goto done;
        }
    }
    // Preserve issues when routine lookups fill the report.
    unsigned slot=report.used;
    if(slot==DIAG_CAPACITY) {
        if(row->result!=DIAG_ANSWER) {
            for(unsigned i=0;i<report.used;i++)
                if(report.rows[i].result==DIAG_ANSWER) {slot=i;break;}
        }
        if(slot==DIAG_CAPACITY) {report.omitted++;goto done;}
        report.omitted+=report.rows[slot].hits;
    } else report.used++;
    report.rows[slot]=*row;
    report.rows[slot].second=report.rows[slot].last=report.elapsed;
    report.rows[slot].hits=1;
done:
    pthread_mutex_unlock(&lock);
}
void diag_page(DiagPage *page,enum DiagAction action,int64_t now) {
    pthread_mutex_lock(&lock);
    tick(now);
    if(action==DIAG_CLEAR && report.mode==DIAG_STOPPED) {
        memset(&report,0,sizeof report);
        memset(page,0,sizeof *page);
    } else if(action==DIAG_START && report.mode==DIAG_IDLE) {
        report.mode=*page->target?DIAG_ARMED:DIAG_RUNNING;
        report.start=now;
        memcpy(report.target,page->target,TITLE);
        if(!++generation) generation++;
        atomic_store(&running,generation);
    } else if(action==DIAG_STOP && (report.mode==DIAG_RUNNING || report.mode==DIAG_ARMED)) {
        report.mode=DIAG_STOPPED;
        atomic_store(&running,0);
    }
    if(report.mode!=DIAG_IDLE) memcpy(page->target,report.target,TITLE);
    page->mode=report.mode;
    page->elapsed=report.elapsed;
    page->total=report.total;
    page->blocked=report.blocked;
    page->errors=report.errors;
    page->psn=report.psn;
    page->omitted=report.omitted;
    unsigned order[DIAG_CAPACITY];
    page->matches=0;
    for(unsigned i=0;i<report.used;i++)
        if(!page->issues || (report.rows[i].result!=DIAG_ANSWER && report.rows[i].result!=DIAG_REDIRECT)) order[page->matches++]=i;
    if(page->index>=page->matches) page->index=page->matches?page->matches-1:0;
    unsigned first=page->index/DIAG_PAGE*DIAG_PAGE;
    memset(page->rows,0,sizeof page->rows);
    page->shown=0;
    while(first<page->matches && page->shown<DIAG_PAGE)
        page->rows[page->shown++]=report.rows[order[first++]];
    pthread_mutex_unlock(&lock);
}
