// Each outstanding query has its own connected UDP socket. The DNS listener
// never waits on the upstream, including while an upstream is unresponsive.
#include "dashboard.h"
#include "history.h"
#include "health_probe.h"
#include "diagnostics.h"
#include "routing.h"
#include "platform.h"
#ifdef NB_BUNDLE
#include "bundle.h"
#include "storage.h"
#include "pairing.h"
#endif
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <stdatomic.h>
#include <poll.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>
#define PACKET 4096
#define SLOTS 48
#define BASE 2
#ifndef UPSTREAM_PORT
#define UPSTREAM_PORT 53
#endif

typedef struct {
    int listener, reason;
    bool temporary,internal;
    uint32_t ticket;
    char game[TITLE];
    DiagRow diagnostic;
    unsigned short type;
    struct sockaddr_storage client;
    socklen_t len;
    char name[NAME];
    int64_t until;
    unsigned char request[PACKET];
    size_t end;
} Job;
static Job jobs[SLOTS];
static struct pollfd fds[BASE+SLOTS];
static Status stats;
static Policy *policy;
static volatile sig_atomic_t running=1;
static void quit(int sig) {(void)sig;running=0;}
static int64_t millis(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC,&t);
    return t.tv_sec*1000LL+t.tv_nsec/1000000;
}
static const char *failure_stage[BASE];
static int listener(int family) {
    const int i=family==AF_INET6;
    failure_stage[i]="socket";
    int fd=socket(family,SOCK_DGRAM,0);
    if(fd<0) return -1;
    failure_stage[i]="bind";
    if(family==AF_INET) {
        struct sockaddr_in a={.sin_family=AF_INET,.sin_port=htons(DNS_PORT),.sin_addr={htonl(INADDR_LOOPBACK)}};
#if defined(__FreeBSD__) || defined(__APPLE__) || defined(PS5)
        a.sin_len=sizeof a;
#endif
        if(!bind(fd,(struct sockaddr *)&a,sizeof a)) return fd;
    } else {
        struct sockaddr_in6 a={.sin6_family=AF_INET6,.sin6_port=htons(DNS_PORT),.sin6_addr=IN6ADDR_LOOPBACK_INIT};
#if defined(__FreeBSD__) || defined(__APPLE__) || defined(PS5)
        a.sin6_len=sizeof a;
#endif
        if(!bind(fd,(struct sockaddr *)&a,sizeof a)) return fd;
    }
    int cause=errno;
    close(fd);
    errno=cause;
    return -1;
}
static unsigned u16(const unsigned char *b) {return ((unsigned)b[0]<<8)|b[1];}
static bool question(Job *j,size_t n) {
    const unsigned char *b=j->request;
    if(n<17 || b[2]&0xf8 || u16(b+4)!=1 || u16(b+6) || u16(b+8)) return false;
    size_t i=12,k=0;
    while(i<n && b[i]) {
        unsigned len=b[i++];
        if(!len || len>63 || i+len>=n || k+len+(k!=0)>=NAME) return false;
        if(k) j->name[k++]='.';
        while(len--) {
            unsigned char ch=b[i++];
            if(!isalnum(ch) && ch!='-' && ch!='_') return false;
            j->name[k++]=(char)tolower(ch);
        }
    }
    if(i+5>n || u16(b+i+3)!=1) return false;
    j->name[k]=0; if(!k) strcpy(j->name,".");
    j->end=i+5; j->type=(unsigned short)u16(b+i+1);
    return true;
}
// Only saved title IDs collect totals. Reordering profiles must never
// transfer a game's history to the title occupying its old slot.
static unsigned fraction[MAX_PROFILES];
static int64_t last_sample;
static unsigned game_index(const char *id) {
    if(policy && *id) for(unsigned i=0;i<policy->cfg.np;i++)
        if(!strcmp(id,policy->cfg.profiles[i].title)) return i;
    return MAX_PROFILES;
}
static void remap_games(const Config *next) {
    GameTotals totals[MAX_PROFILES]={0};
    unsigned remainder[MAX_PROFILES]={0};
    for(unsigned i=0;i<next->np;i++) {
        unsigned old=game_index(next->profiles[i].title);
        if(old<MAX_PROFILES) {
            totals[i]=stats.games[old];
            remainder[i]=fraction[old];
        }
    }
    memcpy(stats.games,totals,sizeof totals);
    memcpy(fraction,remainder,sizeof remainder);
}
static void account_focus(int64_t now) {
    unsigned i=game_index(stats.foreground);
    int64_t elapsed=now-last_sample;
    last_sample=now;
    // Ignore long gaps such as sleep or a stalled service.
    if(i==MAX_PROFILES || elapsed<=0 || elapsed>1000) return;
    fraction[i]+=(unsigned)elapsed;
    if(stats.games[i].seconds<UINT32_MAX) stats.games[i].seconds+=fraction[i]/1000;
    fraction[i]%=1000;
}
static void record(Job *j,int reason) {
    if(stats.used<RECENT) stats.used++;
    memmove(stats.events+1,stats.events,(stats.used-1)*sizeof(Event));
    Event *e=stats.events;
    strcpy(e->domain,j->name);
    e->type=j->type; e->reason=(uint16_t)reason; e->when=(uint32_t)time(NULL);
    unsigned index=game_index(j->game);
    e->hits=1;e->temporary=j->temporary && reason==EXCEPTION;
    strcpy(e->game,index<MAX_PROFILES?j->game:"");
    if(index<MAX_PROFILES && stats.games[index].queries<UINT32_MAX) {
        GameTotals *g=&stats.games[index];
        g->queries++;
        if(reason==ROUTED) g->routed++;
        if(reason>=PERSONAL && reason<FAILED) g->denied++;
    }
    stats.count++;
    if(reason==FAILED) stats.failed++;
    else if(reason>=PERSONAL && reason<FAILED) stats.blocked++;
}
static void reply(Job *j,unsigned char *b,size_t n,int reason) {
    if(sendto(j->listener,b,n,0,(struct sockaddr *)&j->client,j->len)!=(ssize_t)n) reason=FAILED;
    if(!j->internal) record(j,reason);
    if(j->ticket) {
        DiagRow *d=&j->diagnostic;
        d->reason=reason;
        if(reason==FAILED && (d->result==DIAG_ANSWER || d->result>=DIAG_REDIRECT)) d->result=DIAG_LOCAL_ERROR;
        if(reason>=PERSONAL && reason<FAILED) d->result=DIAG_DENIED;
        diag_record(j->ticket,d,millis());
    }
}
static void local(Job *j,int reason) {
    unsigned char *b=j->request;
    b[2]=0x80|(b[2]&1);
    b[3]=0x80|(reason==FAILED?2:3);
    memset(b+6,0,6);
    reply(j,b,j->end,reason);
}
static bool redirect_query(Job *j) {
    Route r;
    if(!route_select(&policy->cfg,j->name,stats.foreground,j->type,millis(),&r)) return false;
    size_t n=route_reply(&r,j->type,j->request,j->end,sizeof j->request);
    if(!n) {local(j,FAILED);return true;}
    if(j->ticket) {
        DiagRow *d=&j->diagnostic;
        d->result=n==j->end?DIAG_SUPPRESSED:DIAG_REDIRECT;
        snprintf(d->source,sizeof d->source,"%s / %.225s",*r.title?r.title:"Console",*r.name?r.name:r.domain);
        if(n>j->end) strcpy(d->destination,j->type==1?r.v4:r.v6);
    }
    reply(j,j->request,n,ROUTED);
    return true;
}
static void end_job(int i) {
    close(fds[BASE+i].fd);
    fds[BASE+i].fd=-1;
}
static void receive_query(int fd) {
    int i=0;
    while(i<SLOTS && fds[BASE+i].fd>=0) i++;
    Job overflow;
    Job *j=i<SLOTS?jobs+i:&overflow;
    j->listener=fd; j->len=sizeof j->client;
    ssize_t n=recvfrom(fd,j->request,PACKET,0,(struct sockaddr *)&j->client,&j->len);
    if(n<0 || !question(j,(size_t)n)) return;
    // Attribute delayed responses to the focus at request time.
    strcpy(j->game,stats.foreground);
    int64_t now=millis();
    j->internal=health_probe_match(&j->client,j->len,j->request,(size_t)n,now);
    j->ticket=j->internal?0:diag_ticket(stats.foreground,now);
    if(j->ticket) {
        DiagRow *d=&j->diagnostic;
        memset(d,0,sizeof *d);
        d->type=j->type;
        strcpy(d->domain,j->name);
        strcpy(d->title,stats.foreground);
    }
    j->temporary=false;
    if(!policy) {local(j,FAILED);return;}
    j->reason=explain_decision(policy,j->name,stats.session,j->ticket?j->diagnostic.source:NULL);
    if(j->reason>=PERSONAL){local(j,j->reason);return;}
    j->temporary=j->reason==EXCEPTION && timed_left(j->name,millis());
    if(redirect_query(j)) return;
    if(i==SLOTS){local(j,FAILED);return;}
    int up=resolver_socket(&policy->cfg);
    if(up<0 || send(up,j->request,(size_t)n,0)!=n) {
        if(up>=0) close(up);
        local(j,FAILED);return;
    }
    j->until=millis()+2000;
    fds[BASE+i].fd=up;
}
static void upstream(int i) {
    Job *j=jobs+i;
    struct pollfd *p=fds+BASE+i;
    if(p->revents&POLLIN) {
        unsigned char buf[PACKET+1];
        ssize_t n=recv(p->fd,buf,sizeof buf,0);
        if(n>=(ssize_t)j->end && n<=PACKET && (buf[2]&0xf8)==0x80 &&
           u16(buf)==u16(j->request) && u16(buf+4)==1 &&
           !memcmp(buf+12,j->request+12,j->end-12)) {
            if(j->ticket) {
                first_address(buf,(size_t)n,j->end,j->type,j->diagnostic.destination);
                j->diagnostic.rcode=buf[3]&15;
                j->diagnostic.result=(buf[2]&2)?DIAG_TRUNCATED:(buf[3]&15)?DIAG_DNS_RCODE:
                    !u16(buf+6)?DIAG_EMPTY_ANSWER:DIAG_ANSWER;
            }
            if(j->reason==EXCEPTION && policy) {
                int current=explain_decision(policy,j->name,stats.session,j->ticket?j->diagnostic.source:NULL);
                if(current>=PERSONAL) {local(j,current);end_job(i);return;}
            }
            reply(j,buf,(size_t)n,(buf[3]&15)==2?FAILED:j->reason);
            end_job(i);return;
        }
    }
    if((p->revents&(POLLERR|POLLNVAL|POLLHUP)) || millis()>=j->until) {
        if(j->ticket && !(p->revents&(POLLERR|POLLNVAL|POLLHUP))) j->diagnostic.result=DIAG_TIMEOUT;
        local(j,FAILED);end_job(i);
    }
}
static bool observe;
static void select_session(bool changed) {
    if(!policy) return;
    const Config *c=&policy->cfg;
    time_t now=time(NULL);
    unsigned active=session_for(c,stats.foreground,now);
    bool manual=active && active==c->manual && c->expires>now && c->expires-now<=SESSION_SECONDS;
    if(!changed && active==stats.session && manual==!!stats.manual) return;
#if defined(NB_BUNDLE) || defined(NB_FOCUS_FIXTURE)
    static char announced[TITLE];
    const char *id=active && !manual?c->profiles[active-1].title:"";
    if(*id && strcmp(announced,id) && !c->quiet) {
        char notice[128];
        snprintf(notice,sizeof notice,"Profile active: %s (%s)",c->profiles[active-1].name,id);
        platform_notice(notice);
    }
    strcpy(announced,id);
#endif
    stats.session=active;
    stats.manual=manual;
    snprintf(stats.label,sizeof stats.label,"%s",active?c->profiles[active-1].name:"");
    // Discard any upstream answer that would now be denied.
    for(int i=0;i<SLOTS;i++) if(fds[BASE+i].fd>=0) {
        char source[NAME];
        int result=explain_decision(policy,jobs[i].name,active,jobs[i].ticket?source:NULL);
        if(result>=PERSONAL && jobs[i].ticket) strcpy(jobs[i].diagnostic.source,source);
        if(result>=PERSONAL){local(&jobs[i],result);end_job(i);}
    }
}
static void reload(void) {
    static bool seen_file;
    static Config candidate;
    struct stat s;
    if(!stat(STATE,&s)) seen_file=true;
    else if(errno!=ENOENT || seen_file) {stats.errors=1;return;}
    // Atomic replacements can reuse an earlier inode after a bad revision.
    // Compare the small parsed manifest, never the identity of its inode.
    if(!read_config(&candidate,STATE)) {stats.errors=1;return;}
    if(policy && !memcmp(&candidate,&policy->cfg,sizeof candidate)) {
        stats.errors=0;return;
    }
    Policy *next=compile_policy(&candidate);
    if(!next){stats.errors=1;return;}
    if(policy) remap_games(&candidate);
    else history_load(&candidate,&stats);
    observe=false;
    for(unsigned i=0;i<candidate.np;i++) if(candidate.profiles[i].title[0]) observe=true;
    release_policy(policy);
    policy=next;
    stats.errors=0; stats.mode=candidate.mode; stats.revision=candidate.revision;
    stats.active=(unsigned)next->global_count;
    select_session(true);
}
static atomic_bool retry_requested;
void dns_retry_now(void) {atomic_store(&retry_requested,true);}

static int *socket_error(int index) {
    return index?&stats.dns6_error:&stats.dns4_error;
}

static void recover_dns(void) {
    for(int i=0;i<BASE;i++) {
        if(fds[i].fd>=0) continue;
        int fd=listener(i?AF_INET6:AF_INET);
        *socket_error(i)=fd<0?(errno?errno:EIO):0;
        fds[i].fd=fd;
        fds[i].revents=0;
    }
}
static void lost_socket(int index) {
    health_probe_reset(index?AF_INET6:AF_INET);
    int fd=fds[index].fd;
    // An fd may be reused on the next retry. Drop replies tied to the old fd.
    for(int j=0;j<SLOTS;j++)
        if(fds[BASE+j].fd>=0 && jobs[j].listener==fd) end_job(j);
    close(fd);
    fds[index].fd=-1;
    failure_stage[index]="poll";
    *socket_error(index)=EIO;
}
static const char *reason(int err) {
    if(!err) return "listening";
    if(err==EADDRINUSE) return "address in use";
    if(err==EPERM || err==EACCES) return "permission denied";
    return strerror(err);
}
static void report_services(int dashboard_error, const char *dashboard_stage, int64_t now) {
    static int64_t next_heartbeat;
    static int last4=-1,last6=-1,last_ui=-1;
    static const char *stages[BASE], *last_stage, *last_result;
    const char *result=dashboard_handshake();
    int a=stats.dns4_error,b=stats.dns6_error;
    bool changed=last4!=a || last6!=b || last_ui!=dashboard_error ||
        last_stage!=dashboard_stage || stages[0]!=failure_stage[0] || stages[1]!=failure_stage[1];
    if(!changed && result==last_result && now<next_heartbeat) return;
    last_result=result;
    next_heartbeat=now+30000;
    last_stage=dashboard_stage;
    for(int i=0;i<BASE;i++) stages[i]=failure_stage[i];
    char text[768];
    snprintf(text,sizeof text,"netBlocker " NB_VERSION "\n"
        "Dashboard TCP 19780  %s (%d)  %s\nIPv4 UDP %d  %s (%d)  %s\nIPv6 UDP %d  %s (%d)  %s\n%s\n"
#ifdef NB_BUNDLE
        "Build ID " NB_BUILD_ID "\n"
#endif
        "Game detection: %s\n"
        "Last dashboard handshake: %s\nPID: %ld\nHeartbeat Unix time: %lld\n",
        reason(dashboard_error),dashboard_error,dashboard_stage,
        DNS_PORT,reason(a),a,a?stages[0]:"127.0.0.1",
        DNS_PORT,reason(b),b,b?stages[1]:"::1",
        a || b || dashboard_error?"Retrying unavailable services automatically.":"All local listeners ready.",
        !stats.detector?"idle":stats.detector==1?"waiting or unavailable":
            *stats.foreground?"active title":"no confirmed title",
        result,(long)getpid(),(long long)time(NULL));
    if(changed) fprintf(stderr,"%s",text);
#ifdef NB_BUNDLE
    nb_status_file(ROOT "/service.log",text);
    if(last_ui<0 && dashboard_error)
        platform_notice("Dashboard unavailable. Retrying. Check /data/netBlocker/service.log");
    else if(last4<0 && (a || b))
        platform_notice("DNS is limited. Open netBlocker for details. Retrying automatically.");
    else if(last4>=0 && (last4 || last6) && !a && !b)
        platform_notice("Both local DNS listeners are ready.");
#endif
    last4=a;last6=b;last_ui=dashboard_error;
}

// The kernel releases this lock when the process exits, including a crash.
// Never infer that a stale file or an occupied DNS port belongs to netBlocker.
static int claim_instance(void) {
    const char *path=ROOT "/service.lock";
    int fd=open(path,O_CREAT|O_RDWR|O_NOFOLLOW,0600);
    if(fd<0) return -1;
    struct flock lock={.l_type=F_WRLCK,.l_whence=SEEK_SET};
    if(fcntl(fd,F_SETLK,&lock)==0) return fd;
    int cause=errno;
    close(fd);
    if(cause==EAGAIN || cause==EACCES) return -2;
#ifdef O_EXLOCK
    if(cause==ENOSYS || cause==EINVAL || cause==EOPNOTSUPP || cause==ENOLCK) {
        fd=open(path,O_CREAT|O_RDWR|O_NOFOLLOW|O_EXLOCK|O_NONBLOCK,0600);
        if(fd>=0) return fd;
        if(errno==EWOULDBLOCK) return -2;
        return -1;
    }
#endif
    errno=cause;
    return -1;
}

int main(void) {
    if(!init_root()) {
        perror("netBlocker data directory");
#ifdef NB_BUNDLE
        platform_notice("Cannot access /data/netBlocker. Check storage and permissions.");
#endif
        return 1;
    }
    int guard=claim_instance();
    if(guard==-2) {
#ifdef NB_BUNDLE
        platform_notice("Another netBlocker instance is already running.");
#endif
        return 0;
    }
    if(guard<0) {
        int error=errno;
        fprintf(stderr,"Instance lock failed (%d)\n",error);
        // Some payload filesystems cannot provide record locks. Do not
        // change a title or policy concurrently without exclusive ownership.
#ifdef NB_BUNDLE
        platform_notice("Cannot lock the data folder. Check /data/netBlocker/install.log");
        char failure[192];
        snprintf(failure,sizeof failure,"Cannot lock the service file (%d, %s). Check write access.",error,strerror(error));
        install_status(failure);
#endif
        return 1;
    }
    signal(SIGPIPE,SIG_IGN);signal(SIGINT,quit);signal(SIGTERM,quit);
#ifdef NB_BUNDLE
    // Offline bootstrap must not depend on network, DNS, curl or threads.
    install_status("Checking the embedded Media title.");
    if(install_app()) platform_notice(store_dashboard()?
        "Store dashboard verified. Keep the ELF and dashboard on the same release.":
        "Media files verified. Allow ShadowMountPlus to scan PPSA48753.");
    else if(store_dashboard()) platform_notice("Check store dashboard and ELF versions. See install.log.");
    else platform_notice("Media install failed. Check /data/netBlocker/install.log");
    nb_status_file(ROOT "/service.log","netBlocker " NB_VERSION "\nStarting the service.\n");
#endif
    if(!init_dirs()) {
        perror("netBlocker cache or import directory");
#ifdef NB_BUNDLE
        nb_status_file(ROOT "/service.log","Cannot create cache or import folder. Check permissions.\n");
        platform_notice("Cannot access the cache or import folder. Check service.log");
#endif
        close(guard);
        return 1;
    }
#ifdef NB_BUNDLE
    if(nb_absent(STATE)) {
        static Config first;
        defaults(&first);
        if(!save_config(&first)) fprintf(stderr,"netBlocker: using in-memory defaults\n");
    }
#endif
    int rc,previous=0;
    while(running && (rc=net_start())!=0) {
        if(previous!=rc) {
            char text[192];
            snprintf(text,sizeof text,"netBlocker " NB_VERSION "\nNetwork initialization failed (0x%08x). Retrying.\n",(unsigned)rc);
            fprintf(stderr,"%s",text);
#ifdef NB_BUNDLE
            nb_status_file(ROOT "/service.log",text);
            if(!previous) platform_notice("Network startup failed. Retrying automatically.");
#endif
            previous=rc;
        }
        for(int i=0;running && i<30;i++) poll(NULL,0,100);
    }
    if(!running) {close(guard);return 0;}
    for(int i=0;i<BASE+SLOTS;i++){fds[i].fd=-1;fds[i].events=POLLIN;}
    reload();
    bool dashboard=false;
    int loop_error=0;
    int ui_error=0;
    const char *ui_stage="not started";
    int64_t next_reload=millis()+500, next_status=0, next_dns=0, next_ui=0;
    while(running) {
        int64_t now=millis();
        if(now>=next_reload) {reload();next_reload=now+500;}
        if(atomic_exchange(&retry_requested,false) || now>=next_dns) {
            recover_dns();
            next_dns=now+3000;
        }
        if(dashboard && dashboard_error()) {
            ui_error=dashboard_error();
            ui_stage="worker failed";
            dashboard_stop();
            dashboard=false;
            next_ui=now+3000;
        }
        if(!dashboard && now>=next_ui) {
            dashboard=dashboard_start(&stats);
            ui_error=dashboard?0:(errno?errno:EIO);
            ui_stage=dashboard?"loopback":dashboard_failure_stage();
            next_ui=now+3000;
        }
        account_focus(now);
        focus_tick(&stats,now,observe || diag_watches(now) || (policy && policy->cfg.mode==FILTER && routing_watches(&policy->cfg.routes)));
        select_session(false);
        history_checkpoint(policy?&policy->cfg:NULL,&stats,now,false);
        report_services(ui_error,ui_stage,now);
        if(dashboard && now>=next_status) {
            dashboard_publish(&stats);
            next_status=now+100;
        }
        if(poll(fds,BASE+SLOTS,100)<0) {
            if(errno==EINTR) continue;
            loop_error=errno?errno:EIO;
            break;
        }
        for(int i=0;i<SLOTS;i++) if(fds[BASE+i].fd>=0) upstream(i);
        for(int i=0;i<BASE;i++) {
            if(fds[i].fd<0) continue;
            if(fds[i].revents&(POLLNVAL|POLLERR|POLLHUP)) lost_socket(i);
            else if(fds[i].revents&POLLIN) receive_query(fds[i].fd);
        }
    }
    char final_status[384];
    snprintf(final_status,sizeof final_status,
        "netBlocker " NB_VERSION "\nPID: %ld\nService stopping: %s (%d)\nUnix time: %lld\n",
        (long)getpid(),loop_error?strerror(loop_error):"shutdown requested",
        loop_error,(long long)time(NULL));
    fprintf(stderr,"%s",final_status);
#ifdef NB_BUNDLE
    nb_status_file(ROOT "/service.log",final_status);
#endif
    if(dashboard) dashboard_stop();
    for(int i=0;i<BASE+SLOTS;i++) if(fds[i].fd>=0) close(fds[i].fd);
    history_checkpoint(policy?&policy->cfg:NULL,&stats,millis(),true);
    focus_stop();
    release_policy(policy);
    net_stop();
#ifdef NB_BUNDLE
    snprintf(final_status,sizeof final_status,
        "netBlocker " NB_VERSION "\nPID: %ld\nService stopped: %s (%d)\nUnix time: %lld\n",
        (long)getpid(),loop_error?strerror(loop_error):"shutdown requested",
        loop_error,(long long)time(NULL));
    nb_status_file(ROOT "/service.log",final_status);
#endif
    close(guard);
    return loop_error?1:0;
}
