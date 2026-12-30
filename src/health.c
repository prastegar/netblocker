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
// Only fixed, public test names are passed here. Never probe a user's log.
static int probe(int fd,const char *name,int *elapsed) {
    if(fd<0) return -1;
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
    struct pollfd p={.fd=fd,.events=POLLIN};
    ssize_t n=-1;
    if(send(fd,q,off,0)==(ssize_t)off && poll(&p,1,1400)>0 && (p.revents&POLLIN))
        n=recv(fd,buf,sizeof buf,MSG_DONTWAIT);
    close(fd);
    *elapsed=(int)(route_clock()-start);
    if(n<(ssize_t)off || memcmp(q,buf,2) || (buf[2]&0xfa)!=0x80 ||
       buf[4] || buf[5]!=1 || memcmp(q+12,buf+12,off-12)) return -1;
    if(buf[3]&15) return buf[3]&15;
    char ip[IP_TEXT];
    return first_address(buf,(size_t)n,off,1,ip)?0:-2;
}
void health_check(const Config *c,const Status *s,char upstream[128],char filtering[128]) {
    if(s->errors || c->revision!=s->revision) {
        strcpy(upstream,"Wait for the active policy to load and retry.");
        strcpy(filtering,"Filtering not tested.");return;
    }
    Policy *p=compile_policy(c);
    if(!p) {strcpy(upstream,"Cannot load policy.");strcpy(filtering,"Filtering not tested.");return;}
    int ms=0;
    if(session_decide(p,"example.org",s->session)>=PERSONAL) {
        strcpy(upstream,"Policy blocks example.org. Upstream test skipped.");
    } else {
        int result=probe(resolver_socket(c),"example.org",&ms);
        if(!result) snprintf(upstream,128,"Resolver %s    /    Answer in %d ms",resolver_ip(c),ms);
        else if(result>0) snprintf(upstream,128,"Resolver replied in %d ms    /    DNS error %d",ms,result);
        else strcpy(upstream,result==-2?"Resolver responded without a direct IPv4 address.":"No valid resolver response within 1.4 seconds.");
    }
    static const char *tests[]={"update.playstation.net","smetrics.aem.playstation.com","playstation.net","example.org"};
    strcpy(filtering,"No blocked test name. Enable a preset to verify filtering.");
    if(s->dns4_error && s->dns6_error) strcpy(filtering,"No local DNS listener available.");
    else for(unsigned i=0;i<sizeof tests/sizeof *tests;i++) {
        if(session_decide(p,tests[i],s->session)<PERSONAL) continue;
        int result=probe(local_socket(s->dns4_error!=0),tests[i],&ms);
        if(result==3) snprintf(filtering,128,"Blocked %s locally in %d ms",tests[i],ms);
        else strcpy(filtering,"Local filter check failed. Expected a blocked response.");
        break;
    }
    release_policy(p);
}
