#include "history.h"
#include <fcntl.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define TOTALS ROOT "/games.txt"
typedef struct { char id[TITLE]; GameTotals totals; } Entry;
typedef struct { unsigned count; Entry items[MAX_PROFILES]; } History;
static History previous,pending;
static pthread_t writer;
static atomic_bool done;
static bool started,success;
static int64_t next_write;

void history_load(const Config *c,Status *s) {
    FILE *f=fopen(TOTALS,"r");
    if(!f) return;
    char line[128];
    GameTotals loaded[MAX_PROFILES]={0};
    bool ok=fgets(line,sizeof line,f) && !strcmp(line,"netBlocker-games/1\n");
    unsigned rows=0;
    while(ok && fgets(line,sizeof line,f)) {
        char id[TITLE],tail;
        unsigned long long a,b,d,r;
        if(++rows>MAX_PROFILES || sscanf(line,"%15s %llu %llu %llu %llu%c",id,&a,&b,&d,&r,&tail)!=6 ||
           tail!='\n' || !valid_title(id) || a>UINT32_MAX || b>UINT32_MAX || d>b || r>b-d) {
            ok=false;
            break;
        }
        for(unsigned i=0;i<c->np;i++) if(!strcmp(c->profiles[i].title,id))
            loaded[i]=(GameTotals){a,b,d,r};
    }
    if(ok && !ferror(f)) memcpy(s->games,loaded,sizeof loaded);
    fclose(f);
}
static bool save(const History *h) {
    int fd=open(TOTALS ".tmp",O_WRONLY|O_CREAT|O_TRUNC|O_NOFOLLOW,0600);
    if(fd<0) return false;
    FILE *f=fdopen(fd,"w");
    if(!f) {close(fd);return false;}
    fputs("netBlocker-games/1\n",f);
    for(unsigned i=0;i<h->count;i++) {
        const GameTotals *g=&h->items[i].totals;
        fprintf(f,"%s %u %u %u %u\n",h->items[i].id,g->seconds,g->queries,g->denied,g->routed);
    }
    bool ok=!ferror(f) && !fflush(f) && !fsync(fd);
    if(fclose(f)) ok=false;
    if(ok && !rename(TOTALS ".tmp",TOTALS)) return true;
    unlink(TOTALS ".tmp");
    return false;
}
static void *flush(void *unused) {
    (void)unused;
    success=save(&pending);
    if(!success) fprintf(stderr,"Cannot save game totals\n");
    atomic_store(&done,true);
    return NULL;
}
void history_checkpoint(const Config *c,const Status *s,int64_t now,bool final) {
    if(started) {
        if(!final && !atomic_load(&done)) return;
        pthread_join(writer,NULL);
        started=false;
        if(success) previous=pending;
    }
    if(!c || (!final && now<next_write)) return;
    next_write=now+30000;
    memset(&pending,0,sizeof pending);
    for(unsigned i=0;i<c->np;i++) if(c->profiles[i].title[0]) {
        Entry *e=&pending.items[pending.count++];
        strcpy(e->id,c->profiles[i].title);
        e->totals=s->games[i];
    }
    if(!memcmp(&pending,&previous,sizeof pending)) return;
    if(final) {flush(NULL);return;}
    atomic_store(&done,false);
    started=pthread_create(&writer,NULL,flush,NULL)==0;
    if(!started) fprintf(stderr,"Cannot start game totals writer\n");
}
