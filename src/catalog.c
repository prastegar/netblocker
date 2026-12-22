// Read-only catalog. Only a fixed loopback API and known metadata files are consulted.
// Never follow paths or icon URLs supplied in a response.
#include "catalog.h"
#include <curl/curl.h>
#include <dirent.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#ifndef NB_CATALOG_PORT
#define NB_CATALOG_PORT 10101
#endif
#ifdef PS5
#define META_DIR "/user/appmeta"
#define HOME_DIR "/data/homebrew"
#else
#define META_DIR ROOT "/appmeta"
#define HOME_DIR ROOT "/homebrew"
#endif

typedef struct {char id[TITLE],name[96];unsigned sources;} Entry;
enum { SMP=1, META=2, HOME_DIR_SOURCE=4 };
static Entry entries[APP_LIMIT];
static unsigned count,flags;
static AppPage page,ready;
static pthread_t worker;
static pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t wake=PTHREAD_COND_INITIALIZER;
static bool started,stopping,reload,published;
static unsigned serial,offset;
static bool cancelled(unsigned id) {
    pthread_mutex_lock(&lock);
    bool stop=stopping || id!=serial;
    pthread_mutex_unlock(&lock);
    return stop;
}
static void add(const char *id,const char *name,unsigned source) {
    if(!valid_title(id) || !strcmp(id,"PPSA48753")) return;
    unsigned i=0;
    while(i<count && strcmp(id,entries[i].id)) i++;
    if(i==count) {
        if(count==APP_LIMIT) {flags|=CAPPED;return;}
        memset(entries+i,0,sizeof entries[i]);strcpy(entries[i].id,id);count++;
    }
    Entry *e=entries+i;
    e->sources|=source;
    if(!*e->name && name && *name && strcmp(name,id)) {
        while(*name==' ') name++;
        if(*name && strspn(name,"? ")!=strlen(name)) snprintf(e->name,sizeof e->name,"%.95s",name);
    }
}
static int compare_entry(const void *x,const void *y) {
    const Entry *a=x,*b=y;
    int byname=strcasecmp(a->name,b->name);
    return byname?byname:strcmp(a->id,b->id);
}
// Small bounded JSON reader. Only direct game fields are retained. The renderer
// uses an ASCII font, so unsupported glyphs become a single question mark.
typedef struct {const char *p,*end;bool found,status;unsigned id;} Json;
static char peek(Json *j) {
    while(j->p<j->end && strchr(" \t\r\n",*j->p)) j->p++;
    return j->p<j->end?*j->p:0;
}
static bool take(Json *j,char c) {
    if(peek(j)!=c) return false;
    j->p++;return true;
}
static bool string(Json *j,char *out,size_t cap) {
    if(!take(j,'"')) return false;
    size_t n=0;
    while(j->p<j->end) {
        unsigned c=(unsigned char)*j->p++;
        if(c=='"') {if(cap) out[n]=0;return true;}
        if(c<32) return false;
        if(c=='\\') {
            if(j->p==j->end) return false;
            c=(unsigned char)*j->p++;
            if(c=='u') {
                c=0;
                for(int k=0;k<4;k++) {
                    if(j->p==j->end) return false;
                    unsigned ch=(unsigned char)*j->p++;
                    if(ch>='A' && ch<='F') ch+='a'-'A';
                    if(ch>='0' && ch<='9') c=c*16+ch-'0';
                    else if(ch>='a' && ch<='f') c=c*16+ch-'a'+10;
                    else return false;
                }
            } else if(strchr("bfnrt",c)) c=' ';
            else if(!strchr("\"\\/",c)) return false;
        } else if((c&0xc0)==0x80) continue;
        if(n+1<cap) out[n++]=(char)(c>=32 && c<127?c:'?');
    }
    return false;
}
enum Context { ROOT_JSON, GAME_ARRAY, GAME_ROW, SKIP, PARAM };
static bool value(Json *j,unsigned depth,unsigned context,char *local) {
    if(depth>32 || j->p>=j->end) return false;
    if(take(j,'{')) {
        char id[TITLE]={0},name[96]={0};
        if(take(j,'}')) return true;
        do {
            char key[48];
            if(!string(j,key,sizeof key) || !take(j,':')) return false;
            char next=peek(j);
            if(context==ROOT_JSON && !strcmp(key,"status")) {
                if(j->status || !take(j,'0')) return false;
                j->status=true;
            } else if(context==ROOT_JSON && !strcmp(key,"games")) {
                if(j->found || next!='[' || !value(j,depth+1,GAME_ARRAY,NULL)) return false;
                j->found=true;
            } else if(context==GAME_ROW && next=='"' && (!strcmp(key,"title_id") || !strcmp(key,"titleId"))) {
                if(!string(j,id,sizeof id)) return false;
            } else if(context==GAME_ROW && next=='"' && (!strcmp(key,"title_name") || !strcmp(key,"name") || !strcmp(key,"title") || !strcmp(key,"titleName"))) {
                if(!string(j,name,sizeof name)) return false;
            } else if(context==PARAM && next=='"' && !strcmp(key,"titleName") && !*local) {
                if(!string(j,local,96)) return false;
            } else if(!value(j,depth+1,context==PARAM?PARAM:SKIP,local)) return false;
        } while(take(j,','));
        if(!take(j,'}')) return false;
        if(context==GAME_ROW) add(id,name,SMP);
        return true;
    }
    if(take(j,'[')) {
        if(take(j,']')) return true;
        do {
            if(context==GAME_ARRAY && cancelled(j->id)) return false;
            if(!value(j,depth+1,context==GAME_ARRAY?GAME_ROW:SKIP,NULL)) return false;
        } while(take(j,','));
        return take(j,']');
    }
    if(peek(j)=='"') return string(j,NULL,0);
    const char *start=j->p;
    while(j->p<j->end && !strchr(" \t\r\n,]}",*j->p)) j->p++;
    size_t n=(size_t)(j->p-start);
    if((n==4 && (!memcmp(start,"null",4) || !memcmp(start,"true",4))) ||
       (n==5 && !memcmp(start,"false",5))) return true;
    if(!n || n>=48 || !strchr("-0123456789",*start)) return false;
    char number[48],*end;
    memcpy(number,start,n);number[n]=0;strtod(number,&end);return end==number+n;
}
typedef struct {unsigned char *p;size_t len,limit;unsigned id;} Buffer;
static size_t receive(char *data,size_t size,size_t n,void *opaque) {
    Buffer *b=opaque;
    if(!size || n>(b->limit-b->len)/size || cancelled(b->id)) return 0;
    size_t bytes=size*n;
    memcpy(b->p+b->len,data,bytes);b->len+=bytes;return bytes;
}
static int progress(void *opaque,curl_off_t a,curl_off_t b,curl_off_t c,curl_off_t d) {
    (void)a;(void)b;(void)c;(void)d;
    return cancelled(((Buffer *)opaque)->id);
}
static bool request(Buffer *b,const char *id) {
    CURL *h=curl_easy_init();
    if(!h) return false;
    char url[152];
    snprintf(url,sizeof url,"http://127.0.0.1:%u/api/v1/games%s%s%s",(unsigned)NB_CATALOG_PORT,
        id?"/icon?title_id=":"",id?id:"",id?"&size=thumb":"");
    struct curl_slist *headers=NULL;
    b->len=0;
    curl_easy_setopt(h,CURLOPT_URL,url);
    curl_easy_setopt(h,CURLOPT_PROXY,"");
    curl_easy_setopt(h,CURLOPT_FOLLOWLOCATION,0L);
    curl_easy_setopt(h,CURLOPT_NOSIGNAL,1L);
    curl_easy_setopt(h,CURLOPT_CONNECTTIMEOUT_MS,600L);
    curl_easy_setopt(h,CURLOPT_TIMEOUT_MS,id?1400L:6000L);
    curl_easy_setopt(h,CURLOPT_WRITEFUNCTION,receive);
    curl_easy_setopt(h,CURLOPT_WRITEDATA,b);
    curl_easy_setopt(h,CURLOPT_NOPROGRESS,0L);
    curl_easy_setopt(h,CURLOPT_XFERINFOFUNCTION,progress);
    curl_easy_setopt(h,CURLOPT_XFERINFODATA,b);
    if(!id) {
        headers=curl_slist_append(NULL,"Content-Type: application/json");
        curl_easy_setopt(h,CURLOPT_HTTPHEADER,headers);
        curl_easy_setopt(h,CURLOPT_POSTFIELDS,"{\"include_size\":false}");
    }
    long status=0;
    CURLcode rc=curl_easy_perform(h);
    curl_easy_getinfo(h,CURLINFO_RESPONSE_CODE,&status);
    curl_easy_cleanup(h);curl_slist_free_all(headers);
    return rc==CURLE_OK && status==200 && b->len;
}
static int appdir(unsigned source,const char *id) {
    if(!valid_title(id)) return -1;
    char path[128];
    snprintf(path,sizeof path,"%s/%s",source==META?META_DIR:HOME_DIR,id);
    int fd=open(path,O_RDONLY|O_DIRECTORY|O_NOFOLLOW);
    if(fd<0 || source==META) return fd;
    int sub=openat(fd,"sce_sys",O_RDONLY|O_DIRECTORY|O_NOFOLLOW);
    close(fd);return sub;
}
static size_t readfile(int folder,const char *name,void *dst,size_t cap) {
    int fd=openat(folder,name,O_RDONLY|O_NOFOLLOW|O_NONBLOCK);
    if(fd<0) return 0;
    struct stat st;size_t n=0;
    if(!fstat(fd,&st) && S_ISREG(st.st_mode) && st.st_size>0 && (uint64_t)st.st_size<=cap) {
        while(n<(size_t)st.st_size) {
            ssize_t r=read(fd,(char *)dst+n,(size_t)st.st_size-n);
            if(r<=0) {n=0;break;}
            n+=(size_t)r;
        }
    }
    close(fd);return n;
}
static void local_apps(Buffer *b,unsigned source) {
    DIR *dir=opendir(source==META?META_DIR:HOME_DIR);
    if(!dir) return;
    flags|=FROM_DISK;
    struct dirent *item;
    while(!cancelled(b->id) && (item=readdir(dir))) {
        if(!valid_title(item->d_name)) continue;
        int fd=appdir(source,item->d_name);
        if(fd<0) continue;
        size_t n=readfile(fd,"param.json",b->p,128*1024);
        char name[96]={0};
        if(n && !memchr(b->p,0,n)) {
            Json j={.p=(char *)b->p,.end=(char *)b->p+n};
            if(!value(&j,0,PARAM,name)) name[0]=0;
        }
        struct stat st;
        if(n || (!fstatat(fd,"icon0.png",&st,AT_SYMLINK_NOFOLLOW) && S_ISREG(st.st_mode)))
            add(item->d_name,name,source);
        close(fd);
    }
    closedir(dir);
}
static void discover(Buffer *b) {
    count=flags=0;
    if(request(b,NULL) && !memchr(b->p,0,b->len)) {
        Json j={.p=(char *)b->p,.end=(char *)b->p+b->len,.id=b->id};
        if(value(&j,0,ROOT_JSON,NULL) && j.found && j.status && !peek(&j)) flags|=FROM_API;
        else count=flags=0;
    }
    local_apps(b,META);local_apps(b,HOME_DIR_SOURCE);
    for(unsigned i=0;i<count;i++) if(!entries[i].name[0]) strcpy(entries[i].name,entries[i].id);
    qsort(entries,count,sizeof entries[0],compare_entry);
}
static bool cover(Buffer *b,const Entry *e,AppTile *tile) {
    if((e->sources&SMP) && request(b,e->id) && catalog_png(b->p,b->len,tile->rgb)) return true;
    for(unsigned s=META;s<=HOME_DIR_SOURCE;s*=2) if(e->sources&s) {
        int fd=appdir(s,e->id);
        if(fd<0) continue;
        size_t n=readfile(fd,"icon0.png",b->p,b->limit);close(fd);
        if(catalog_png(b->p,n,tile->rgb)) return true;
    }
    return false;
}
static void publish(unsigned id) {
    pthread_mutex_lock(&lock);
    if(serial==id && !stopping) {ready=page;published=true;}
    pthread_mutex_unlock(&lock);
}
static void *load_apps(void *unused) {
    (void)unused;
    unsigned handled=0;
    bool loaded=false;
    for(;;) {
        pthread_mutex_lock(&lock);
        while(handled==serial && !stopping) pthread_cond_wait(&wake,&lock);
        if(stopping) {pthread_mutex_unlock(&lock);return NULL;}
        bool refresh=reload || !loaded;
        handled=serial;
        unsigned first=offset;
        reload=false;
        pthread_mutex_unlock(&lock);
        memset(&page,0,sizeof page);
        Buffer b={.limit=4*1024*1024,.id=handled};
        b.p=malloc(b.limit);
        if(!b.p) {page.flags=CATALOG_FAILED;publish(handled);continue;}
        if(refresh) {discover(&b);loaded=!cancelled(handled);}
        if(cancelled(handled)) {free(b.p);continue;}
        page.flags=flags;page.total=count;page.first=first<count?first:0;
        page.shown=count-page.first;
        if(page.shown>TILE_COUNT) page.shown=TILE_COUNT;
        for(unsigned i=0;i<page.shown;i++) {
            Entry *e=&entries[i+page.first];
            strcpy(page.tiles[i].id,e->id);strcpy(page.tiles[i].name,e->name);
        }
        page.loading=page.shown!=0;publish(handled);
        for(unsigned i=0;i<page.shown && !cancelled(handled);i++) {
            AppTile *t=page.tiles+i;
            t->icon=cover(&b,entries+i+page.first,t);
            if(t->icon && (i%2 || i==0)) publish(handled);
        }
        page.loading=0;publish(handled);
        free(b.p);
    }
}
bool catalog_tick(UI *u) {
    if(u->dialog!=APP_PICKER) return false;
    bool changed=false;
    if(u->catalog_request) {
        u->catalog_request=false;
        if(!started) {
            pthread_attr_t attr;
            int err=pthread_attr_init(&attr);
            if(!err) {
                err=pthread_attr_setstacksize(&attr,1024*1024);
                if(!err) err=pthread_create(&worker,&attr,load_apps,NULL);
                pthread_attr_destroy(&attr);
            }
            if(err) {
                u->apps.flags=CATALOG_FAILED;u->apps.loading=0;return true;
            }
            started=true;
        }
        pthread_mutex_lock(&lock);
        serial++;published=false;offset=u->apps.first;
        reload=reload || u->catalog_reload;u->catalog_reload=false;
        pthread_cond_signal(&wake);
        pthread_mutex_unlock(&lock);
        changed=true;
    }
    pthread_mutex_lock(&lock);
    if(published) {
        unsigned purpose=u->apps.purpose,cursor=u->apps.cursor;
        u->apps=ready;u->apps.purpose=purpose;
        if(cursor<u->apps.shown) u->apps.cursor=cursor;
        published=false;changed=true;
    }
    pthread_mutex_unlock(&lock);
    return changed;
}
void catalog_stop(void) {
    if(!started) return;
    pthread_mutex_lock(&lock);stopping=true;pthread_cond_signal(&wake);pthread_mutex_unlock(&lock);
    pthread_join(worker,NULL);
    started=stopping=reload=published=false;serial=offset=count=flags=0;
    memset(entries,0,sizeof entries);memset(&page,0,sizeof page);memset(&ready,0,sizeof ready);
}
