#include "routing.h"
#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <pthread.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

const char *resolver_ip(const Config *c) {
    return *c->routes.custom?c->routes.custom:resolvers[c->resolver];
}
bool route_ip(const char *s,int family) {
    unsigned char b[16];
    if(!s || !*s || strlen(s)>=IP_TEXT) return false;
    if(family!=6 && inet_pton(AF_INET,s,b)==1)
        return strlen(s)<16 && b[0]!=0 && b[0]!=127 && b[0]<224 && !(b[0]==169 && b[1]==254);
    if(family==4 || inet_pton(AF_INET6,s,b)!=1) return false;
    // Global unicast or unique local only. No mapped addresses, scopes or multicast.
    return (b[0]&0xe0)==0x20 || (b[0]&0xfe)==0xfc;
}
static bool under(const char *s,const char *zone) {
    size_t n=strlen(s),m=strlen(zone);
    return n>=m && (n==m || s[n-m-1]=='.') && !strcmp(s+n-m,zone);
}
static const char *const reserved[]={
    "playstation.net","playstation.com","playstation.org","psndl.net","sony.com",
    "sonyentertainmentnetwork.com","sony.net","account.sony.com","paypal.com",
    "stripe.com","braintreegateway.com","adyen.com","accounts.google.com",
    "login.live.com","login.microsoftonline.com","appleid.apple.com","idmsa.apple.com",
    "github.com","githubusercontent.com","localhost","localdomain","arpa"
};
bool route_protected(const char *s) {
    for(size_t i=0;i<sizeof reserved/sizeof *reserved;i++) if(under(s,reserved[i])) return true;
    return false;
}
const char *route_problem(const Route *r) {
    char s[NAME];memcpy(s,r->domain,sizeof s);
    if(!memchr(s,0,sizeof s) || !normalize(s) || strcmp(s,r->domain) || strchr(s,'_'))
        return "Enter a valid hostname without a port or path.";
    if(route_protected(s)) return "This service is protected from redirects.";
    if(r->children) {
        for(size_t i=0;i<sizeof reserved/sizeof *reserved;i++) if(under(reserved[i],s))
            return "A protected service is inside this domain.";
        const char *dot=strchr(s,'.');
        if(!strchr(dot+1,'.') && strlen(dot+1)==2 && dot-s<=3)
            return "Use a narrower domain for subdomain matching.";
    }
    if(*r->title && !valid_title(r->title)) return "Use four letters and five digits for a title ID.";
    if(!*r->v4 && !*r->v6) return "Enter at least one destination address.";
    if(*r->v4 && !route_ip(r->v4,4)) return "Enter a unicast IPv4 address without a port.";
    if(*r->v6 && !route_ip(r->v6,6)) return "Use a global or private unicast IPv6 address.";
    if(r->enabled>1 || r->children>1) return "Invalid redirect options.";
    for(const unsigned char *p=(const unsigned char *)r->name;*p;p++)
        if(*p<32 || *p>126) return "Use a printable rule name.";
    return NULL;
}
bool route_same(const Route *a,const Route *b) {
    return a->children==b->children && !strcmp(a->domain,b->domain) && !strcmp(a->title,b->title);
}
bool route_overlap(const Route *a,const Route *b) {
    if(*a->title && *b->title && strcmp(a->title,b->title)) return false;
    return !strcmp(a->domain,b->domain) || (a->children && under(b->domain,a->domain))
        || (b->children && under(a->domain,b->domain));
}
bool routing_valid(const Routing *set) {
    if(set->count>MAX_ROUTES || set->paused>1 || (*set->custom && !route_ip(set->custom,0))) return false;
    for(unsigned i=0;i<set->count;i++) {
        if(route_problem(set->items+i)) return false;
        for(unsigned j=0;j<i;j++) if(route_same(set->items+i,set->items+j)) return false;
    }
    return true;
}
static bool field(char *out,size_t cap,char **save) {
    char *t=strtok_r(NULL," ",save);
    if(!t || strlen(t)>=cap) return false;
    if(strcmp(t,"-")) strcpy(out,t);
    return true;
}
bool route_parse(Routing *set,char *on,char **save) {
    if(set->count>=MAX_ROUTES || !on || strlen(on)!=1 || !strchr("01",*on)) return false;
    char *sub=strtok_r(NULL," ",save);
    if(!sub || strlen(sub)!=1 || !strchr("01",*sub)) return false;
    Route r={.enabled=*on=='1',.children=*sub=='1'};
    if(!field(r.title,TITLE,save) || !field(r.domain,NAME,save) || !normalize(r.domain) ||
       !field(r.v4,sizeof r.v4,save) || !field(r.v6,sizeof r.v6,save)) return false;
    if(*save && **save) {
        if(strlen(*save)>=LABEL) return false;
        strcpy(r.name,*save);
    }
    if(route_problem(&r)) return false;
    set->items[set->count++]=r;
    return true;
}
void routes_write(FILE *f,const Routing *s) {
    for(unsigned i=0;i<s->count;i++) {
        const Route *r=s->items+i;
        fprintf(f,"redirect %u %u %s %s %s %s%s%s\n",r->enabled,r->children,
            *r->title?r->title:"-",r->domain,*r->v4?r->v4:"-",*r->v6?r->v6:"-",*r->name?" ":"",r->name);
    }
}
bool routes_export(const Routing *s) {
    if(!routing_valid(s) || !s->count) return false;
    int fd=open(ROUTE_OUT ".tmp",O_WRONLY|O_CREAT|O_EXCL,0600);
    if(fd<0) return false;
    FILE *f=fdopen(fd,"w");
    if(!f) {close(fd);unlink(ROUTE_OUT ".tmp");return false;}
    fputs("# netBlocker redirects v1\n",f);routes_write(f,s);
    bool ok=!ferror(f) && !fflush(f) && !fsync(fd);
    if(fclose(f)) ok=false;
    if(ok && !rename(ROUTE_OUT ".tmp",ROUTE_OUT)) return true;
    unlink(ROUTE_OUT ".tmp");return false;
}
bool routes_import(Routing *s) {
    int fd=open(ROUTE_IN,O_RDONLY|O_NOFOLLOW|O_NONBLOCK);
    if(fd<0) return false;
    struct stat st;
    if(fstat(fd,&st) || !S_ISREG(st.st_mode) || st.st_size>65536) {close(fd);return false;}
    FILE *f=fdopen(fd,"r");
    if(!f) {close(fd);return false;}
    Routing tmp=*s;
    char buf[512];bool ok=true;
    while(ok && fgets(buf,sizeof buf,f)) {
        if(!strchr(buf,'\n')) {ok=false;break;}
        buf[strcspn(buf,"\r\n")]=0;
        if(!*buf || *buf=='#') continue;
        char *save=NULL,*key=strtok_r(buf," ",&save);
        char *on=strtok_r(NULL," ",&save);
        if(!key || strcmp(key,"redirect") || !route_parse(&tmp,on,&save)) {ok=false;break;}
        tmp.items[tmp.count-1].enabled=0;
    }
    ok=ok && !ferror(f) && tmp.count>s->count && routing_valid(&tmp);
    fclose(f);
    if(ok) *s=tmp;
    return ok;
}

// A trial never touches policy.txt. Its lifetime is independent of Media.
static pthread_mutex_t trial_lock=PTHREAD_MUTEX_INITIALIZER;
static Route trial;
static int64_t deadline;
int64_t route_clock(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC,&t);
    return t.tv_sec*1000LL+t.tv_nsec/1000000;
}
unsigned trial_read(Route *r,int64_t now) {
    pthread_mutex_lock(&trial_lock);
    unsigned left=0;
    if(deadline && now>=deadline) {deadline=0;memset(&trial,0,sizeof trial);}
    if(deadline) {
        left=(unsigned)((deadline-now+999)/1000);
        if(left>TRIAL_SECONDS) left=TRIAL_SECONDS;
        if(r) *r=trial;
    } else if(r) memset(r,0,sizeof *r);
    pthread_mutex_unlock(&trial_lock);
    return left;
}
bool trial_start(const Route *r,int64_t now) {
    if(route_problem(r)) return false;
    pthread_mutex_lock(&trial_lock);
    bool ok=now>=deadline;
    if(ok) {trial=*r;trial.enabled=1;deadline=now+TRIAL_SECONDS*1000;}
    pthread_mutex_unlock(&trial_lock);
    return ok;
}
void trial_stop(void) {
    pthread_mutex_lock(&trial_lock);
    memset(&trial,0,sizeof trial);deadline=0;
    pthread_mutex_unlock(&trial_lock);
}
bool routing_watches(const Routing *s) {
    if(s->paused) return false;
    for(unsigned i=0;i<s->count;i++) if(s->items[i].enabled && *s->items[i].title) return true;
    Route temp;
    return trial_read(&temp,route_clock()) && *temp.title;
}
bool route_select(const Config *c,const char *host,const char *title,unsigned type,int64_t now,Route *out) {
    if(c->mode!=FILTER || c->routes.paused || (type!=1 && type!=28 && type!=64 && type!=65) ||
       route_protected(host)) return false;
    Route temp;
    bool testing=trial_read(&temp,now)!=0;
    unsigned best=0;
    for(unsigned i=0;i<c->routes.count+testing;i++) {
        const Route *r=i<c->routes.count?c->routes.items+i:&temp;
        if(!r->enabled || (*r->title && strcmp(r->title,title))) continue;
        if(r->children?!under(host,r->domain):strcmp(host,r->domain)!=0) continue;
        // Title first, then exact, then longest suffix. Trial wins equal keys.
        unsigned score=(*r->title?1024:0)+(r->children?0:512)+(unsigned)strlen(r->domain);
        if(score>=best) {best=score;*out=*r;}
    }
    return best!=0;
}
size_t route_reply(const Route *r,unsigned type,unsigned char *b,size_t end,size_t cap) {
    if(end<17 || end>cap) return 0;
    const char *target=type==1?r->v4:type==28?r->v6:"";
    unsigned n=type==1?4:16;
    if(*target && (cap-end<12+n || inet_pton(type==1?AF_INET:AF_INET6,target,b+end+12)!=1)) return 0;
    b[2]=0x80|(b[2]&1); b[3]=0x80;
    memset(b+6,0,6);
    // Suppress missing families and HTTPS/SVCB hints for the matched name.
    if(!*target) return end;
    const unsigned char rr[]={0xc0,12,0,(unsigned char)type,0,1,0,0,0,10,0,(unsigned char)n};
    memcpy(b+end,rr,sizeof rr);b[7]=1;
    return end+12+n;
}

#ifndef UPSTREAM_PORT
#define UPSTREAM_PORT 53
#endif
int resolver_socket(const Config *c) {
    const char *ip=resolver_ip(c);
#ifdef TEST_UPSTREAM
    if(!*c->routes.custom) ip="127.0.0.1";
#endif
    struct sockaddr_in a={.sin_family=AF_INET,.sin_port=htons(UPSTREAM_PORT)};
    struct sockaddr_in6 b={.sin6_family=AF_INET6,.sin6_port=htons(UPSTREAM_PORT)};
    bool v6=strchr(ip,':')!=NULL;
    int af=v6?AF_INET6:AF_INET;
    if(inet_pton(af,ip,v6?(void *)&b.sin6_addr:(void *)&a.sin_addr)!=1) return -1;
    int fd=socket(af,SOCK_DGRAM,0);
    if(fd>=0 && connect(fd,v6?(struct sockaddr *)&b:(struct sockaddr *)&a,v6?sizeof b:sizeof a)) {
        close(fd);return -1;
    }
    return fd;
}
static unsigned get16(const unsigned char *p) {return (p[0]<<8)|p[1];}
// No decompression or pointer chasing. Show only a direct address for the queried name.
bool first_address(const unsigned char *b,size_t n,size_t end,unsigned type,char out[IP_TEXT]) {
    if((type!=1 && type!=28) || end<17 || end>n || !get16(b+6) || (b[2]&2) || (b[3]&15)) return false;
    size_t i=end;
    if(n-i>=2 && b[i]==0xc0 && b[i+1]==12) i+=2;
    else if(n-i>=end-16 && !memcmp(b+i,b+12,end-16)) i+=end-16;
    else return false;
    size_t len=type==1?4:16;
    if(n-i<10+len || get16(b+i)!=type || get16(b+i+2)!=1 || get16(b+i+8)!=len) return false;
    return inet_ntop(type==1?AF_INET:AF_INET6,b+i+10,out,IP_TEXT)!=NULL;
}
// Explicit user action on the dashboard worker. Never send a blocked name to an upstream.
void compare_dns(const Config *c,const char *host,const char *title,unsigned type,char out[160]) {
    char name[NAME];
    if(strlen(host)>=NAME) {strcpy(out,"Invalid domain.");return;}
    strcpy(name,host);
    if(!normalize(name) || route_protected(name) || (type!=1 && type!=28)) {
        strcpy(out,"Choose an unprotected A or AAAA lookup.");return;
    }
    Policy *p=compile_policy(c);
    bool allowed=p && session_decide(p,name,session_for(c,title,time(NULL)))<PERSONAL;
    release_policy(p);
    if(!allowed) {strcpy(out,"Blocked by policy. No query sent.");return;}
    unsigned char q[300]={0,0,1,0,0,1},buf[4096];
    unsigned id=(unsigned)route_clock();
    q[0]=(unsigned char)(id>>8);q[1]=(unsigned char)id;
    size_t end=12;
    char *save=NULL;
    for(char *s=strtok_r(name,".",&save);s;s=strtok_r(NULL,".",&save)) {
        size_t len=strlen(s);q[end++]=(unsigned char)len;
        memcpy(q+end,s,len);end+=len;
    }
    q[end+2]=(unsigned char)type;q[end+4]=1;end+=5;
    int fd=resolver_socket(c);
    if(fd<0) {strcpy(out,"Cannot reach resolver.");return;}
    struct pollfd poller={.fd=fd,.events=POLLIN};
    ssize_t n=-1;
    if(send(fd,q,end,0)==(ssize_t)end && poll(&poller,1,900)>0 && (poller.revents&POLLIN))
        n=recv(fd,buf,sizeof buf,MSG_DONTWAIT);
    close(fd);
    char ip[IP_TEXT];
    if(n<(ssize_t)end || (buf[2]&0xf8)!=0x80 || get16(buf)!=get16(q) || get16(buf+4)!=1 ||
       memcmp(buf+12,q+12,end-12)) strcpy(out,"No valid response from resolver.");
    else if(first_address(buf,(size_t)n,end,type,ip)) snprintf(out,160,"Upstream answer    %s",ip);
    else if(buf[3]&15) snprintf(out,160,"Upstream DNS error    RCODE %u",buf[3]&15);
    else strcpy(out,"No direct address in the first answer.");
}
