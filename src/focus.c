// One background query at a time. Only the DNS thread writes Status.
#include "net.h"
#include <string.h>

#if defined(PS5) || defined(NB_FOCUS_FIXTURE)
#include <pthread.h>
#include "fg_state.h"
#include "fg_member.h"

enum { SAMPLE_MS=800, EXPIRE_MS=1600, RETRY_MS=5000 };

typedef struct {
    int64_t requested;
    bool available;
    char title[TITLE];
} Sample;

static Sample query(int64_t requested) {
    Sample sample={.requested=requested};
    struct fg_state_response state={0};
    if(fg_state_query(&state)!=0) return sample;
    sample.available=true;
    // v0.1 reports low, medium and high as 0, 1 and 2. A loaded
    // process by itself is insufficient evidence of controller focus.
    if(state.classification!=FG_STATE_CLASS_ACTIVE_RUNNING ||
       (state.confidence!=1 && state.confidence!=2)) return sample;
    const char *title=(const char *)state.NB_FG_TITLE;
    if(memchr(title,0,sizeof state.NB_FG_TITLE) && valid_title(title))
        memcpy(sample.title,title,10);
    return sample;
}

static struct {
    pthread_mutex_t lock;
    pthread_cond_t wake;
    pthread_t thread;
    bool stop, pending, busy;
    uint64_t generation;
    int64_t requested;
    Sample latest;
} worker={.lock=PTHREAD_MUTEX_INITIALIZER,.wake=PTHREAD_COND_INITIALIZER};
// The scheduler is owned exclusively by the service thread.
static bool started,watching;
static int64_t next_query;

static void *detect(void *unused) {
    (void)unused;
    pthread_mutex_lock(&worker.lock);
    for(;;) {
        while(!worker.stop && !worker.pending)
            pthread_cond_wait(&worker.wake,&worker.lock);
        if(worker.stop) break;
        worker.pending=false;
        worker.busy=true;
        const uint64_t generation=worker.generation;
        const int64_t requested=worker.requested;
        pthread_mutex_unlock(&worker.lock);

        Sample result=query(requested);

        pthread_mutex_lock(&worker.lock);
        worker.busy=false;
        if(worker.generation==generation) worker.latest=result;
    }
    pthread_mutex_unlock(&worker.lock);
    return NULL;
}

static bool start_worker(void) {
    pthread_attr_t attr;
    if(pthread_attr_init(&attr)) return false;
    // Keep detector scratch space off the payload's main stack.
    int rc=pthread_attr_setstacksize(&attr,2u*1024u*1024u);
    if(!rc) rc=pthread_create(&worker.thread,&attr,detect,NULL);
    pthread_attr_destroy(&attr);
    return rc==0;
}

void focus_tick(Status *s,int64_t now,bool wanted) {
    if(!wanted) {
        if(watching && started) {
            pthread_mutex_lock(&worker.lock);
            worker.generation++;
            worker.pending=false;
            worker.latest=(Sample){0};
            pthread_mutex_unlock(&worker.lock);
        }
        next_query=0;
        watching=false;
        s->detector=0;
        s->foreground[0]=0;
        return;
    }
    watching=true;
    if(!started && now>=next_query) {
        started=start_worker();
        if(!started) next_query=now+RETRY_MS;
    }
    if(!started) {
        s->detector=1;
        s->foreground[0]=0;
        return;
    }
    pthread_mutex_lock(&worker.lock);
    if(now>=next_query && !worker.pending && !worker.busy) {
        worker.requested=now;
        worker.pending=true;
        next_query=now+SAMPLE_MS;
        pthread_cond_signal(&worker.wake);
    }
    Sample current=worker.latest;
    pthread_mutex_unlock(&worker.lock);
    // Expire from request time, even if a slow query finishes much later.
    if(current.available && now>=current.requested && now-current.requested<EXPIRE_MS) {
        s->detector=2;
        memcpy(s->foreground,current.title,sizeof current.title);
    } else {
        s->detector=1;
        s->foreground[0]=0;
    }
}

void focus_stop(void) {
    if(!started) return;
    pthread_mutex_lock(&worker.lock);
    worker.stop=true;
    pthread_cond_signal(&worker.wake);
    pthread_mutex_unlock(&worker.lock);
    pthread_join(worker.thread,NULL);
    started=false;
    worker.stop=false;
    worker.pending=false;
    worker.latest=(Sample){0};
    watching=false;
    next_query=0;
}
#else
// The desktop dashboard can always use manual profiles.
void focus_tick(Status *s,int64_t now,bool wanted) {
    (void)now;
    s->detector=wanted?1:0;
    s->foreground[0]=0;
}
void focus_stop(void) {}
#endif
