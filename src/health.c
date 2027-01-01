#include "health_probe.h"
#include "maintenance.h"
#include "routing.h"
#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

static int local_socket(bool v6) {
    struct sockaddr_in a={.sin_family=AF_INET,.sin_port=htons(DNS_PORT),.sin_addr={htonl(INADDR_LOOPBACK)}};
    struct sockaddr_in6 b={.sin6_family=AF_INET6,.sin6_port=htons(DNS_PORT),.sin6_addr=IN6ADDR_LOOPBACK_INIT};
#if defined(__FreeBSD__) || defined(__APPLE__) || defined(PS5)
    a.sin_len=sizeof a;b.sin6_len=sizeof b;
#endif
    int fd=socket(v6?AF_INET6:AF_INET,SOCK_DGRAM,0);
    if(fd>=0 && connect(fd,v6?(struct sockaddr *)&b:(struct sockaddr *)&a,v6?sizeof b:sizeof a)) {
        close(fd);return -1;
    }
    return fd;
}
// Fixed names only. Register the fully assembled question before sending.
// Unregister before close so that a reused UDP port cannot inherit a probe.
static HealthResult probe(int fd,const char *name,bool local) {
    HealthResult r={.outcome=HEALTH_UNAVAILABLE};
    if(fd<0) return r;
    unsigned char q[300]={0,0,1,0,0,1},buf[4096];
    int64_t start=route_clock();
    q[0]=(unsigned char)(start>>8);q[1]=(unsigned char)start;
    size_t off=12;
    while(*name) {
        size_t n=strcspn(name,".");
        q[off++]=(unsigned char)n;
        memcpy(q+off,name,n);off+=n;name+=n;
        if(*name) name++;
    }
    q[off+2]=q[off+4]=1;off+=5;
    if(local && !health_probe_begin(fd,q,off,start)) {close(fd);return r;}
    struct pollfd p={.fd=fd,.events=POLLIN};
    ssize_t n=-1;
    if(send(fd,q,off,0)==(ssize_t)off) {
        int ready=poll(&p,1,HEALTH_TIMEOUT_MS);
        if(!ready) r.outcome=HEALTH_TIMEOUT;
        if(ready>0 && (p.revents&POLLIN)) n=recv(fd,buf,sizeof buf,MSG_DONTWAIT);
    }
    bool ours=!local || health_probe_finish();
    close(fd);
    r.elapsed=(int)(route_clock()-start);
    if(n<0 || !ours) return r;
    r.outcome=HEALTH_INVALID;
    if(n<(ssize_t)off || memcmp(q,buf,2) || (buf[2]&0xfa)!=0x80 ||
       buf[4] || buf[5]!=1 || memcmp(q+12,buf+12,off-12)) return r;
    r.rcode=buf[3]&15;
    char ip[IP_TEXT];
    r.outcome=r.rcode?HEALTH_RCODE:first_address(buf,(size_t)n,off,1,ip)?HEALTH_ANSWER:HEALTH_NO_ADDRESS;
    return r;
}
void health_check(const Config *c,const Status *s,HealthReport *r) {
    *r=(HealthReport){.revision=c->revision,.session=s->session,
        .dns4_error=s->dns4_error,.dns6_error=s->dns6_error};
    strcpy(r->resolver,resolver_ip(c));
    Policy *p=s->errors || c->revision!=s->revision?NULL:compile_policy(c);
    if(!p) {
        r->upstream.outcome=HEALTH_POLICY;
    } else {
        if(session_decide(p,"example.org",s->session)>=PERSONAL) r->upstream.outcome=HEALTH_SKIPPED;
        else r->upstream=probe(resolver_socket(c),"example.org",false);
        static const char *tests[]={"update.playstation.net","smetrics.aem.playstation.com","playstation.net","example.org"};
        if(s->dns4_error && s->dns6_error) r->local.outcome=HEALTH_UNAVAILABLE;
        else for(unsigned i=0;i<sizeof tests/sizeof *tests;i++) {
            if(session_decide(p,tests[i],s->session)<PERSONAL) continue;
            strcpy(r->test,tests[i]);
            r->local=probe(local_socket(s->dns4_error!=0),tests[i],true);
            break;
        }
        release_policy(p);
    }
    r->completed=route_clock();
}
bool health_current(const HealthReport *r,const UI *u,int64_t now) {
    return now>=r->completed && now-r->completed<300000 && !u->damaged && !u->live.errors &&
        r->revision==u->cfg.revision && r->revision==u->live.revision && r->session==u->live.session &&
        r->dns4_error==u->live.dns4_error && r->dns6_error==u->live.dns6_error &&
        !strcmp(r->resolver,resolver_ip(&u->cfg));
}
void health_text(const HealthReport *r,char upstream[128],char filtering[128]) {
    const HealthResult *a=&r->upstream,*b=&r->local;
    switch(a->outcome) {
    case HEALTH_ANSWER:snprintf(upstream,128,"Resolver %s    /    Answer in %d ms",r->resolver,a->elapsed);break;
    case HEALTH_RCODE:snprintf(upstream,128,"Resolver replied in %d ms    /    DNS error %d",a->elapsed,a->rcode);break;
    case HEALTH_SKIPPED:strcpy(upstream,"Policy blocks example.org. Upstream test skipped.");break;
    case HEALTH_TIMEOUT:strcpy(upstream,"Resolver timed out after 1.4 seconds.");break;
    case HEALTH_INVALID:strcpy(upstream,"Invalid reply from the configured resolver.");break;
    case HEALTH_NO_ADDRESS:strcpy(upstream,"Resolver replied without a direct IPv4 address.");break;
    case HEALTH_POLICY:strcpy(upstream,"Cannot load the active policy. Check settings and retry.");break;
    default:strcpy(upstream,"Resolver unavailable. Check your connection and DNS address.");break;
    }
    if(b->outcome==HEALTH_RCODE && b->rcode==3)
        snprintf(filtering,128,"Blocked %s locally in %d ms",r->test,b->elapsed);
    else if(a->outcome==HEALTH_POLICY) strcpy(filtering,"Filtering not tested.");
    else if(b->outcome==HEALTH_UNTESTED) strcpy(filtering,"No blocked test name. Local test skipped.");
    else if(b->outcome==HEALTH_UNAVAILABLE) strcpy(filtering,"Local DNS check unavailable. Check listener status.");
    else if(b->outcome==HEALTH_TIMEOUT) strcpy(filtering,"Local DNS test timed out. Check listener status.");
    else strcpy(filtering,"Local filter check failed. Expected a blocked response.");
}
