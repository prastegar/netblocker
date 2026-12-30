// This worker owns the UI and writes policy. A separate update worker
// handles release transfers while DNS continues polling.
#include "dashboard.h"
#include "maintenance.h"
#include "routing.h"
#include "catalog.h"
#include "state_export.h"
#include <errno.h>
#include <fcntl.h>
#include <curl/curl.h>
#include <poll.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>

static int listener_fd=-1;
static atomic_bool stopping;
static bool stop_requested(void) {return atomic_load(&stopping);}
static pthread_t worker;
static bool started; /* Owned by the service thread. */
static atomic_int worker_error;
enum { HS_NONE, HS_SETUP, HS_REJECTED, HS_PROTOCOL, HS_IO, HS_ACCEPTED };
static atomic_int last_handshake;
const char *dashboard_handshake(void) {
    static const char *const result[]={
        "none yet", "socket setup failed", "build token rejected",
        "invalid protocol", "transport interrupted", "accepted"
    };
    return result[atomic_load(&last_handshake)];
}
static const char *failure_stage="none"; /* Service thread only. */
static pthread_mutex_t client_lock=PTHREAD_MUTEX_INITIALIZER;
static int client_fd=-1;

int dashboard_error(void) { return atomic_load(&worker_error); }
const char *dashboard_failure_stage(void) { return failure_stage; }
static UI ui;
static uint8_t snapshot[NB_IPC_MAX_PAYLOAD];

// Only the DNS thread writes this snapshot. No socket I/O, file access or
// rendering occurs while the mutex is held.
static pthread_mutex_t status_lock=PTHREAD_MUTEX_INITIALIZER;
static Status latest;
void dashboard_publish(const Status *current) {
    pthread_mutex_lock(&status_lock);
    latest=*current;
    pthread_mutex_unlock(&status_lock);
}
static bool refresh(void) {
    pthread_mutex_lock(&status_lock);
    Status snapshot=latest;
    pthread_mutex_unlock(&status_lock);
    return refresh_activity(&ui,&snapshot);
}

static int64_t monotonic_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC,&ts);
    return ts.tv_sec*1000LL+ts.tv_nsec/1000000;
}
static bool respond(nb_transport *io,uint32_t id,bool changed) {
    if(ui.exit) return nb_message(io,NB_IPC_CLOSE,id,NULL,0);
    if(!changed) return nb_message(io,NB_IPC_UNCHANGED,id,NULL,0);
    nb_ipc_writer w={snapshot,sizeof snapshot,0};
    if(!nb_state_export(&w,&ui)) {
        fprintf(stderr,"Dashboard state export failed\n");
        (void)nb_message(io,NB_IPC_ERROR,id,NULL,0);
        return false;
    }
    return nb_message(io,NB_IPC_STATE,id,snapshot,w.pos);
}
static void session(int fd) {
    nb_transport io={.fd=fd,.cancelled=stop_requested};
    if(!nb_timeouts(&io,3)) {
        atomic_store(&last_handshake,HS_SETUP);
        return;
    }
    if(!nb_pair(&io,true)) {
        int result=io.rejected?HS_REJECTED:(errno==EPROTO?HS_PROTOCOL:HS_IO);
        atomic_store(&last_handshake,result);
        return;
    }
    atomic_store(&last_handshake,HS_ACCEPTED);
    memset(&ui,0,sizeof ui);
    ui.damaged=!read_config(&ui.cfg,STATE);
    if(ui.damaged) defaults(&ui.cfg);
    ui.col=(int)ui.cfg.mode;
    bool changed=true;
    uint32_t id=1;
    unsigned start=(unsigned)monotonic_ms(),last=0;
    while(!atomic_load(&stopping)) {
        unsigned char key;
        if(!nb_input(&io,id,&key)) return;
        ui.now=(unsigned)monotonic_ms()-start;
        bool recovery_visible=ui.dialog==DNS_RECOVERY;
        if(changed || ui.now-last>=500) {
            if(refresh()) changed=true;
#ifdef NB_BUNDLE
            updates_tick(monotonic_ms(),ui.dialog==NORMAL || ui.dialog==UPDATE_PANEL);
            if(updates_refresh(&ui.updates)) changed=true;
#endif
            last=ui.now;
        }
        if(ui.message_until && ui.now>=ui.message_until) {
            ui.message_until=0;
            changed=true;
        }
        // Do not deliver a button intended for a just-dismissed dialog to
        // the controls underneath it.
        if(key && !(recovery_visible && ui.dialog!=DNS_RECOVERY)) {
            bool was_log=ui.tab==LOG;
            step(&ui,key);
            if(was_log || ui.tab==LOG) refresh();
            changed=true;
            if(ui.retry_dns) {dns_retry_now();ui.retry_dns=false;}
        }
#ifdef NB_BUNDLE
        if(ui.request) {
            updates_request(ui.request);
            ui.request=UPDATE_IDLE;
            updates_refresh(&ui.updates);
        }
#endif
        if(ui.dialog!=TOOL_WORK && maintenance_tick(&ui,monotonic_ms(),time(NULL))) changed=true;
        // Offer only on an idle input frame, after processing recovery and dialogs.
        if(!key && offer_update(&ui)) changed=true;
        if(catalog_tick(&ui)) changed=true;
        if(ui.dialog==DIAGNOSTICS) {
            DiagPage previous=ui.diag;
            diag_page(&ui.diag,ui.diag_action,monotonic_ms());
            ui.diag_action=DIAG_NONE;
            if(memcmp(&previous,&ui.diag,sizeof previous)) changed=true;
        }
        if(ui.dialog>=ROUTE_LIST && ui.dialog<=ROUTE_REVIEW) {
            unsigned before=ui.routing.remaining;
            ui.routing.remaining=trial_read(&ui.routing.trial,route_clock());
            if(ui.routing.remaining!=before) changed=true;
        }
        if(!respond(&io,id,changed) || ui.exit || ++id==0) return;
        changed=false;
        if(ui.dialog==TOOL_WORK) {
            maintenance_tick(&ui,monotonic_ms(),time(NULL));
            ui.dialog=TOOLS;
            ui.now=(unsigned)monotonic_ms()-start;
            ui.message_until=ui.now+4200;
            changed=true;
        }
        if(ui.ready) {
            ui.ready=false;
            char err[200]={0};
            char *bytes=fetch_list_interruptible(ui.pending_path,ui.pending_remote,
                                                 err,sizeof err,stop_requested);
            if(stop_requested()) {free(bytes);return;}
            ui.now=(unsigned)monotonic_ms()-start;
            finish_import(&ui,bytes,err);
            free(bytes);
            changed=true;
        }
    }
}
static void *serve(void *unused) {
    (void)unused;
#ifdef NB_BUNDLE
    updates_init(monotonic_ms());
#endif
    struct pollfd p={.fd=listener_fd,.events=POLLIN};
    while(!atomic_load(&stopping)) {
#ifdef NB_BUNDLE
        // The dashboard socket can be idle for the entire game session.
        updates_tick(monotonic_ms(),true);
#endif
        maintenance_tick(NULL,monotonic_ms(),time(NULL));
        int rc=poll(&p,1,200);
        if(rc<0) {
            if(errno==EINTR) continue;
            atomic_store(&worker_error,errno?errno:EIO); break;
        }
        if(!rc) continue;
        if(p.revents&(POLLERR|POLLHUP|POLLNVAL)) {
            atomic_store(&worker_error,EIO); break;
        }
        if(!(p.revents&POLLIN)) continue;
        struct sockaddr_in addr;
        socklen_t len=sizeof addr;
        int fd=accept(p.fd,(struct sockaddr *)&addr,&len);
        if(fd<0) {
            if(errno==EINTR || errno==EAGAIN || errno==EWOULDBLOCK || errno==ECONNABORTED) continue;
            atomic_store(&worker_error,errno?errno:EIO); break;
        }
        pthread_mutex_lock(&client_lock);
        client_fd=fd;
        bool stop=atomic_load(&stopping);
        pthread_mutex_unlock(&client_lock);
        if(!stop && addr.sin_family==AF_INET && addr.sin_addr.s_addr==htonl(INADDR_LOOPBACK)) session(fd);
        pthread_mutex_lock(&client_lock);
        client_fd=-1;
        close(fd);
        pthread_mutex_unlock(&client_lock);
    }
    return NULL;
}
bool dashboard_start(const Status *initial) {
    if(started) {errno=EALREADY;return false;}
    atomic_store(&stopping,false);
    atomic_store(&worker_error,0);
    atomic_store(&last_handshake,HS_NONE);
    dashboard_publish(initial);
    struct sockaddr_in addr={.sin_family=AF_INET,.sin_port=htons(NB_DISPLAY_PORT),
                             .sin_addr={htonl(INADDR_LOOPBACK)}};
#if defined(__FreeBSD__) || defined(__APPLE__) || defined(PS5)
    addr.sin_len=sizeof addr;
#endif
    failure_stage="curl initialization";
    if(curl_global_init(CURL_GLOBAL_DEFAULT)!=CURLE_OK) {errno=EIO;return false;}
    failure_stage="socket";
    listener_fd=socket(AF_INET,SOCK_STREAM,0);
    int err=listener_fd<0?errno:0,yes=1;
    if(!err) {
        failure_stage="setsockopt";
        if(setsockopt(listener_fd,SOL_SOCKET,SO_REUSEADDR,&yes,sizeof yes)) err=errno;
        if(!err) {failure_stage="bind";if(bind(listener_fd,(struct sockaddr *)&addr,sizeof addr)) err=errno;}
        if(!err) {failure_stage="listen";if(listen(listener_fd,2)) err=errno;}
        if(!err) {
            failure_stage="nonblocking listener";
            int flags=fcntl(listener_fd,F_GETFL,0);
            if(flags<0 || fcntl(listener_fd,F_SETFL,flags|O_NONBLOCK)) err=errno;
        }
    }
    pthread_attr_t attr;
    if(!err) failure_stage="thread attributes";
    if(!err && !(err=pthread_attr_init(&attr))) {
        // Config snapshots plus the import/save stack exceed small defaults.
        err=pthread_attr_setstacksize(&attr,2*1024*1024);
        if(!err) {failure_stage="thread creation";err=pthread_create(&worker,&attr,serve,NULL);}
        pthread_attr_destroy(&attr);
    }
    if(!err) {started=true;failure_stage="none";return true;}
    if(listener_fd>=0) close(listener_fd);
    listener_fd=-1;
    curl_global_cleanup();
    errno=err;
    return false;
}
void dashboard_stop(void) {
    if(!started) return;
    atomic_store(&stopping,true);
    pthread_mutex_lock(&client_lock);
    if(client_fd>=0) shutdown(client_fd,SHUT_RDWR);
    pthread_mutex_unlock(&client_lock);
    pthread_join(worker,NULL);
    maintenance_stop();
    catalog_stop();
#ifdef NB_BUNDLE
    updates_stop();
#endif
    close(listener_fd);
    listener_fd=-1;
    started=false;
    curl_global_cleanup();
}
