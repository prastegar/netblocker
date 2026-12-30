#include "net.h"
#include "routing.h"
#include "view.h"
#include <ctype.h>
#include <pthread.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

const char *resolvers[]={NB_RESOLVERS};

static bool directory(const char *p) {
    struct stat s;
    if(mkdir(p,0700)==0) return true;
    return errno==EEXIST && !lstat(p,&s) && S_ISDIR(s.st_mode);
}
bool init_root(void) { return directory(ROOT); }
bool init_dirs(void) { return init_root() && directory(CACHE) && directory(INBOX); }

void defaults(Config *c) {
    memset(c,0,sizeof *c);
    c->revision=1;
    c->mode=FILTER;
    // Each enabled preset denies DNS for that category.
    c->presets=UPDATE | TELEMETRY | PSN;
}

bool normalize(char *s) {
    size_t n=strlen(s), label=0;
    if(n && s[n-1]=='.') s[--n]=0;
    if(!n || n>=NAME || !strchr(s,'.')) return false;
    bool letter=false;
    for(size_t i=0;i<n;i++) {
        unsigned char ch=(unsigned char)s[i];
        if(ch=='.') {
            if(!label || s[i-1]=='-') return false;
            label=0;
        } else {
            if(ch>127 || (!isalnum(ch) && ch!='-' && ch!='_')) return false;
            if((!label && ch=='-') || ++label>63) return false;
            if(isalpha(ch)) letter=true;
            s[i]=(char)tolower(ch);
        }
    }
    return letter && label && s[n-1]!='-' && strcmp(s,"localhost.localdomain");
}
static bool clean(const char *s) {
    if(!*s || strlen(s)>=SOURCE) return false;
    for(;*s;s++) if((unsigned char)*s<32 || (unsigned char)*s>126) return false;
    return true;
}
bool is_remote(const char *s) {
    if(!clean(s) || strncmp(s,"https://",8) || strpbrk(s," @\\#")) return false;
    size_t n=strcspn(s+8,"/?");
    if(!n || n>=NAME) return false;
    char host[NAME];
    memcpy(host,s+8,n); host[n]=0;
    return normalize(host) && !strchr(host,'_');
}
static bool number(const char *s,unsigned *out) {
    if(!s || !isdigit((unsigned char)*s)) return false;
    char *end;
    errno=0;
    unsigned long n=strtoul(s,&end,10);
    if(errno || *end || n>UINT32_MAX) return false;
    *out=(unsigned)n;
    return true;
}

bool valid_title(const char *id) {
    if(strlen(id)!=9) return false;
    for(int i=0;i<4;i++) if(id[i]<'A' || id[i]>'Z') return false;
    for(int i=4;i<9;i++) if(id[i]<'0' || id[i]>'9') return false;
    return true;
}
bool profiles_valid(const Config *c) {
    if(c->np>MAX_PROFILES || c->nl>MAX_LISTS || c->manual>c->np ||
       (!!c->expires != !!c->manual)) return false;
    for(unsigned i=0;i<c->np;i++) {
        const Profile *a=c->profiles+i;
        if(!clean(a->name) || strlen(a->name)>=LABEL || a->name[0]==' ' ||
           (a->title[0] && !valid_title(a->title)) || a->mode>DENY_DNS ||
           (a->mask>>c->nl) || ((a->mode==DENY_LIST || a->mode==ONLY_LIST) && !a->mask)) return false;
        for(unsigned j=0;j<i;j++) {
            const Profile *b=c->profiles+j;
            if(!strcasecmp(a->name,b->name) || (a->title[0] && !strcmp(a->title,b->title))) return false;
        }
    }
    return true;
}
bool list_in_use(const Config *c,unsigned list) {
    for(unsigned i=0;i<c->np;i++)
        if(c->profiles[i].mask & (1u<<list)) return true;
    return false;
}
void drop_list(Config *c,unsigned idx) {
    if(idx>=c->nl || list_in_use(c,idx)) return;
    for(unsigned i=0;i<c->np;i++) {
        uint32_t m=c->profiles[i].mask, low=(1u<<idx)-1;
        c->profiles[i].mask=(m&low)|((m>>1)&~low);
    }
    c->nl--;
    memmove(c->lists+idx,c->lists+idx+1,(c->nl-idx)*sizeof(List));
}
void drop_profile(Config *c,unsigned idx) {
    if(idx>=c->np) return;
    if(c->manual==idx+1) c->manual=c->expires=0;
    else if(c->manual>idx+1) c->manual--;
    c->np--;
    memmove(c->profiles+idx,c->profiles+idx+1,(c->np-idx)*sizeof(Profile));
}
unsigned session_for(const Config *c,const char *foreground,time_t now) {
    if(c->mode!=FILTER) return 0;
    if(c->manual && now>=0 && c->expires>now && c->expires-now<=SESSION_SECONDS)
        return c->manual;
    if(foreground && valid_title(foreground)) {
        for(unsigned i=0;i<c->np;i++) if(!strcmp(c->profiles[i].title,foreground)) return i+1;
    }
    return 0;
}
// Profiles reference immutable cache IDs on disk. A small bit mask indexes
// list slots in memory so refresh can replace an ID without losing its scope.
static bool parse_profile(Config *c,char *value,char **save) {
    if(c->np>=MAX_PROFILES) return false;
    Profile *a=c->profiles+c->np;
    char *title=strtok_r(NULL," ",save), *ids=strtok_r(NULL," ",save);
    if(!number(value,&a->mode) || !title || !ids || !*save || strlen(*save)>=LABEL) return false;
    if(strcmp(title,"-")) {
        if(!valid_title(title)) return false;
        strcpy(a->title,title);
    }
    if(strcmp(ids,"-")) {
        while(ids) {
            char *tail=strchr(ids,',');
            if(tail) *tail++=0;
            unsigned id,i=0;
            if(!number(ids,&id)) return false;
            while(i<c->nl && c->lists[i].id!=id) i++;
            if(i==c->nl || (a->mask&(1u<<i))) return false;
            a->mask|=1u<<i;
            ids=tail;
        }
    }
    strcpy(a->name,*save);
    c->np++;
    return true;
}

static bool parse_entry(Config *c,char *line) {
    char *save=NULL, *key=strtok_r(line," \t",&save);
    // Tagged comments keep this manifest readable by older installers.
    if(key && !strcmp(key,"#netblocker-settings")) {
        return number(strtok_r(NULL," ",&save),&c->refresh) && c->refresh<=3 &&
               number(strtok_r(NULL," ",&save),&c->quiet) && c->quiet<=1 &&
               !strtok_r(NULL," ",&save);
    }
    if(!key || key[0]=='#') return true;
    char *value=strtok_r(NULL," \t",&save);
    if(!value) return false;
    if(!strcmp(key,"redirect")) return route_parse(&c->routes,value,&save);
    if(!strcmp(key,"profile")) return parse_profile(c,value,&save);
    if(!strcmp(key,"session")) {
        return !c->manual && number(value,&c->manual) && c->manual &&
               number(strtok_r(NULL," ",&save),&c->expires) && !strtok_r(NULL," ",&save);
    }
    if(!strcmp(key,"list")) {
        unsigned id,count,on,remote;
        if(c->nl>=MAX_LISTS || !number(value,&id) || !id ||
           !number(strtok_r(NULL," ",&save),&count) || !count || count>MAX_DOMAINS ||
           !number(strtok_r(NULL," ",&save),&on) || on>1 ||
           !number(strtok_r(NULL," ",&save),&remote) || remote>1 ||
           !save || !clean(save) || (remote && !is_remote(save))) return false;
        for(unsigned i=0;i<c->nl;i++) if(c->lists[i].id==id) return false;
        List *l=&c->lists[c->nl++];
        l->id=id; l->count=count; l->enabled=on; l->remote=remote;
        strcpy(l->source,save);
        return true;
    }
    if(strtok_r(NULL," \t",&save)) return false;
    if(!strcmp(key,"pause_redirects")) return number(value,&c->routes.paused) && c->routes.paused<=1;
    if(!strcmp(key,"custom_dns")) {
        if(*c->routes.custom || !route_ip(value,0)) return false;
        strcpy(c->routes.custom,value);
        return true;
    }
    if(!strcmp(key,"mode")) return number(value,&c->mode) && c->mode<=OPEN;
    if(!strcmp(key,"presets")) return number(value,&c->presets) && c->presets<8;
    if(!strcmp(key,"resolver")) return number(value,&c->resolver) && c->resolver<3;
    if((!strcmp(key,"allow") || !strcmp(key,"block")) && normalize(value) && c->nr<MAX_PERSONAL) {
        Rule *r=&c->rules[c->nr++];
        strcpy(r->domain,value); r->allow=!strcmp(key,"allow");
        return true;
    }
    return false;
}

#define POLICY_HEADER "netBlocker/2 "

bool read_config(Config *c,const char *path) {
    defaults(c);
    FILE *f=fopen(path,"r");
    if(!f) return errno==ENOENT;
    bool ok=read_manifest(c,f);
    fclose(f);
    return ok;
}
bool read_manifest(Config *c,FILE *f) {
    defaults(c);
    char line[768]; bool ok=false;
    const size_t prefix=sizeof POLICY_HEADER-1;
    if(fgets(line,sizeof line,f) && !strncmp(line,POLICY_HEADER,prefix)) {
        line[strcspn(line,"\r\n")]=0;
        ok=number(line+prefix,&c->revision) && c->revision;
    }
    while(ok && fgets(line,sizeof line,f)) {
        if(!strchr(line,'\n')) {ok=false; break;}
        line[strcspn(line,"\r\n")]=0;
        ok=parse_entry(c,line);
    }
    ok=ok && !ferror(f) && profiles_valid(c) && routing_valid(&c->routes);
    return ok;
}
void cache_path(char *out,unsigned id) { snprintf(out,128,CACHE "/%08x.txt",id); }
static int compare(const void *a,const void *b) {
    return strcmp(*(const char *const *)a,*(const char *const *)b);
}
void release_policy(Policy *p) {
    if(!p) return;
    for(size_t i=0;i<p->n;i++) free(p->domains[i]);
    free(p->domains); free(p);
}
static bool load_list(Policy *p,const List *l) {
    char path[128], line[NAME+3];
    cache_path(path,l->id);
    if(l->count>MAX_DOMAINS-p->n) return false;
    char **next=realloc(p->domains,(p->n+l->count)*sizeof *next);
    if(!next) return false;
    p->domains=next;
    FILE *f=fopen(path,"r");
    if(!f) return false;
    unsigned n=0;
    bool ok=true;
    while(fgets(line,sizeof line,f)) {
        size_t len=strlen(line);
        if(!len || line[len-1]!='\n' || n>=l->count) {ok=false;break;}
        line[len-1]=0;
        if(!normalize(line) || !(p->domains[p->n]=strdup(line))) {ok=false;break;}
        n++; p->n++;
    }
    ok=ok && !ferror(f) && n==l->count;
    fclose(f);
    return ok;
}
Policy *compile_policy(const Config *c) {
    if(!profiles_valid(c) || !routing_valid(&c->routes) || c->resolver>=3) return NULL;
    Policy *p=calloc(1,sizeof *p);
    if(!p) return NULL;
    p->cfg=*c;
    for(unsigned i=0;i<c->nl;i++) {
        if(!c->lists[i].enabled && !list_in_use(c,i)) continue;
        p->offset[i]=p->n;
        if(!load_list(p,&c->lists[i])) {
            release_policy(p);
            return NULL;
        }
        if(c->lists[i].enabled) p->global_count+=c->lists[i].count;
        qsort(p->domains+p->offset[i],c->lists[i].count,sizeof *p->domains,compare);
    }
    return p;
}
static bool finish(FILE *f,const char *tmp,const char *path,bool ok) {
    if(ferror(f) || fflush(f) || fsync(fileno(f))) ok=false;
    if(fclose(f)) ok=false;
    if(ok && !rename(tmp,path)) return true;
    unlink(tmp); return false;
}
bool save_config(Config *c) {
    Policy *test=compile_policy(c);
    if(!test) return false;
    release_policy(test);
    FILE *f=fopen(STATE ".tmp","w");
    if(!f) return false;
    unsigned revision=c->revision==UINT32_MAX?1:c->revision+1;
    if(!finish(f,STATE ".tmp",STATE,write_manifest(f,c,revision))) return false;
    c->revision=revision;
    return true;
}
bool write_manifest(FILE *f,const Config *c,unsigned revision) {
    if(c->refresh>3 || c->quiet>1) return false;
    fprintf(f,POLICY_HEADER "%u\nmode %u\npresets %u\nresolver %u\n",revision,c->mode,c->presets,c->resolver);
    for(unsigned i=0;i<c->nr;i++) fprintf(f,"%s %s\n",c->rules[i].allow?"allow":"block",c->rules[i].domain);
    for(unsigned i=0;i<c->nl;i++) {
        const List *l=&c->lists[i];
        fprintf(f,"list %u %u %d %d %s\n",l->id,l->count,l->enabled,l->remote,l->source);
    }
    for(unsigned i=0;i<c->np;i++) {
        const Profile *a=c->profiles+i;
        fprintf(f,"profile %u %s ",a->mode,a->title[0]?a->title:"-");
        bool first=true;
        for(unsigned j=0;j<c->nl;j++) if(a->mask&(1u<<j)) {
            fprintf(f,"%s%u",first?"":",",c->lists[j].id);
            first=false;
        }
        fprintf(f,"%s %s\n",first?"-":"",a->name);
    }
    if(c->manual) fprintf(f,"session %u %u\n",c->manual,c->expires);
    if(c->routes.paused) fprintf(f,"pause_redirects 1\n");
    if(*c->routes.custom) fprintf(f,"custom_dns %s\n",c->routes.custom);
    routes_write(f,&c->routes);
    if(c->refresh || c->quiet) fprintf(f,"#netblocker-settings %u %u\n",c->refresh,c->quiet);
    return !ferror(f);
}
static char *entry(char *s) {
    if(!strncmp(s,"\xef\xbb\xbf",3)) s+=3;
    s+=strspn(s," \t");
    if(!*s || *s=='!' || *s=='#' || *s==';' || *s=='[') return NULL;
    char *hash=strchr(s,'#');
    if(hash) {
        if(hash==s || !isspace((unsigned char)hash[-1])) return "";
        *hash=0;
    }
    size_t len=strlen(s);
    while(len && isspace((unsigned char)s[len-1])) s[--len]=0;
    if(!len) return NULL;
    size_t first=strcspn(s," \t");
    if(first<len) {
        s[first]=0;
        if(strcmp(s,"0.0.0.0") && strcmp(s,"127.0.0.1") && strcmp(s,"::") && strcmp(s,"::1")) return "";
        s+=first+1; s+=strspn(s," \t");
    }
    if(!strncmp(s,"||",2)) {
        size_t n=strlen(s);
        if(s[n-1]!='^') return "";
        s[n-1]=0; s+=2;
    } else if(!strncmp(s,"*.",2)) s+=2;
    return normalize(s)?s:"";
}
bool import_list(Config *c,const char *source,bool remote,char *bytes,int index,unsigned *skipped) {
    *skipped=0;
    if(!clean(source) || (remote && !is_remote(source)) || index < -1 ||
       index>=(int)c->nl || (index==-1 && c->nl>=MAX_LISTS)) return false;
    unsigned id=c->revision;
    char path[128];
    do { if(++id==0) id=1; cache_path(path,id); } while(!access(path,F_OK));
    FILE *f=fopen(CACHE "/import.tmp","w");
    if(!f) return false;
    unsigned n=0;
    char *save=NULL;
    for(char *s=strtok_r(bytes,"\r\n",&save);s;s=strtok_r(NULL,"\r\n",&save)) {
        char *d=entry(s);
        if(!d) continue;
        if(!*d){ (*skipped)++; continue; }
        if(++n>MAX_DOMAINS) break;
        fprintf(f,"%s\n",d);
    }
    if(!finish(f,CACHE "/import.tmp",path,n && n<=MAX_DOMAINS)) return false;
    List l={.id=id,.count=n,.enabled=index<0 || c->lists[index].enabled,.remote=remote};
    strcpy(l.source,source);
    if(index<0) index=(int)c->nl++;
    c->lists[index]=l;
    return true;
}
void prune_cache(const Config *old,const Config *next) {
    for(unsigned i=0;i<old->nl;i++) {
        bool keep=false;
        for(unsigned j=0;j<next->nl;j++) if(old->lists[i].id==next->lists[j].id) keep=true;
        if(!keep) {char path[128];cache_path(path,old->lists[i].id);unlink(path);}
    }
}
static bool suffix(const char *s,const char *target) {
    size_t n=strlen(s),m=strlen(target);
    return n>=m && (n==m || s[n-m-1]=='.') && !strcmp(s+n-m,target);
}
static bool listed(const Policy *p,unsigned idx,const char *s) {
    const List *l=p->cfg.lists+idx;
    for(const char *d=s;d;) {
        if(bsearch(&d,p->domains+p->offset[idx],l->count,sizeof *p->domains,compare)) return true;
        d=strchr(d,'.');
        if(d) d++;
    }
    return false;
}
static int base_decision(const Policy *p,const char *s,char *source) {
    const Config *c=&p->cfg;
    if(c->mode==LOCK) return LOCKED;
    if(c->mode==OPEN) return PASS;
    if(timed_left(s,route_clock())) {
        if(source) strcpy(source,"Temporary exact-host exception");
        return EXCEPTION;
    }
    size_t best=0;
    int result=PASS;
    for(unsigned i=0;i<c->nr;i++) {
        const Rule *r=&c->rules[i];
        size_t len=strlen(r->domain);
        if(len>=best && suffix(s,r->domain)) {
            best=len;
            if(source) strcpy(source,r->domain);
            result=r->allow?EXCEPTION:PERSONAL;
        }
    }
    if(best) return result;
    if((c->presets&UPDATE) && suffix(s,"update.playstation.net")) return UPDATES;
    if((c->presets&TELEMETRY) && (suffix(s,"telemetry-console.api.playstation.com") ||
       suffix(s,"smetrics.aem.playstation.com"))) return METRICS;
    if((c->presets&PSN) && (suffix(s,"playstation.net") || suffix(s,"playstation.com") ||
       suffix(s,"psndl.net"))) return NETWORK;
    for(unsigned i=0;i<c->nl;i++) if(c->lists[i].enabled && listed(p,i,s)) {
        if(source) snprintf(source,NAME,"Global list %u  /  ID %u",i+1,c->lists[i].id);
        return IMPORTED;
    }
    return PASS;
}
// A focus signal is not proof of socket ownership. It may add restrictions
// but can never exempt an unknown process from a global denial.
int decide(const Policy *p,const char *s) {
    return base_decision(p,s,NULL);
}
int session_decide(const Policy *p,const char *s,unsigned session) {
    return explain_decision(p,s,session,NULL);
}
int explain_decision(const Policy *p,const char *s,unsigned session,char source[NAME]) {
    if(source) source[0]=0;
    int base=base_decision(p,s,source);
    if(base>=PERSONAL || p->cfg.mode!=FILTER || !session || session>p->cfg.np) return base;
    const Profile *a=&p->cfg.profiles[session-1];
    if(a->mode==STANDARD) return base;
    if(a->mode==DENY_DNS) {
        if(source) snprintf(source,NAME,"%s / Block all DNS",a->name);
        return SESSION_BLOCK;
    }
    unsigned match=0;
    for(unsigned i=0;i<p->cfg.nl;i++) {
        if((a->mask&(1u<<i)) && listed(p,i,s)) {match=i+1;break;}
    }
    if((a->mode==DENY_LIST)!=!!match) return base;
    if(source) {
        if(match) snprintf(source,NAME,"%s / Block selected / List %u",a->name,match);
        else snprintf(source,NAME,"%s / Outside selected lists",a->name);
    }
    return SESSION_BLOCK;
}

// Temporary exceptions are deliberately absent from policy files and backups.
// Lockdown precedes them and foreground policy still applies afterwards.
static pthread_mutex_t timer_lock=PTHREAD_MUTEX_INITIALIZER;
static struct { char name[NAME]; int64_t until; } timers[TIMERS];
bool timed_set(const char *domain,unsigned minutes,int64_t now) {
    char name[NAME];
    if(strlen(domain)>=NAME || (minutes && minutes!=5 && minutes!=15 && minutes!=30)) return false;
    strcpy(name,domain);
    if(!normalize(name)) return false;
    pthread_mutex_lock(&timer_lock);
    unsigned slot=TIMERS;
    for(unsigned i=0;i<TIMERS;i++) {
        if(!strcmp(name,timers[i].name)) {slot=i;break;}
        if(timers[i].until<=now) slot=i;
    }
    if(slot<TIMERS) {
        strcpy(timers[slot].name,name);
        timers[slot].until=now+minutes*60000LL;
    }
    pthread_mutex_unlock(&timer_lock);
    return slot<TIMERS;
}
unsigned timed_left(const char *domain,int64_t now) {
    unsigned result=0;
    pthread_mutex_lock(&timer_lock);
    for(unsigned i=0;i<TIMERS;i++) if(timers[i].until>now) {
        if(!domain) result++;
        else if(!strcmp(timers[i].name,domain)) {
            result=(unsigned)((timers[i].until-now+999)/1000);
            break;
        }
    }
    pthread_mutex_unlock(&timer_lock);
    return result;
}
void timed_clear(void) {
    pthread_mutex_lock(&timer_lock);
    memset(timers,0,sizeof timers);
    pthread_mutex_unlock(&timer_lock);
}
