// Self-updates only replace the matching managed ELF on disk. Activation
// belongs to the user's loader. No downloaded code runs in this process.
#include "updates.h"
#include "platform.h"
#include "bundle.h"
#include "storage.h"
#include "https.h"
#include <openssl/evp.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define LIVE ROOT "/netBlocker.elf"
#define PREVIOUS ROOT "/previous.bin"
// Enabling the old auto-check setting never granted install consent.
#define PREFERENCE ROOT "/auto-install"
enum { START_DELAY=30000, CHECK_INTERVAL=12*60*60*1000, RETRY_INTERVAL=30*60*1000 };
#define MAX_ELF (64u*1024u*1024u)
#define RECORD 128u

// Little-endian wire format shared with package.py. Never cast network bytes
// to a C struct. Bytes 0..63 are signed, bytes 64..127 are the signature.
typedef struct { unsigned char bytes[RECORD]; } Receipt;
typedef struct {
    UpdateState view;
    Receipt current, candidate, previous;
} Channel;
static Channel state,job;
static enum UpdateAction task;
static pthread_t worker;
static atomic_bool finished,cancelled;
static bool started;
static int64_t next_check;
static char announced[20];

static uint32_t field(const Receipt *r,size_t offset) {
    const unsigned char *p=r->bytes+offset;
    return (uint32_t)p[0] | (uint32_t)p[1]<<8 | (uint32_t)p[2]<<16 | (uint32_t)p[3]<<24;
}
static uint32_t version(const Receipt *r) {
    return (field(r,12)*1000u+field(r,16))*1000u+field(r,20);
}
static void label(char *dst,const Receipt *r) {
    uint32_t v=version(r);
    snprintf(dst,20,"%u.%u.%u",v/1000000,v/1000%1000,v%1000);
}
static bool authentic(const Receipt *r) {
    uint32_t size=field(r,24),offset=field(r,28);
    if(memcmp(r->bytes,"netBlocker3",12) || field(r,12)>999 || field(r,16)>999 ||
       field(r,20)>999 || size>MAX_ELF || size<RECORD+64 || offset<64 || offset>size-RECORD)
        return false;
    EVP_PKEY *key=EVP_PKEY_new_raw_public_key(EVP_PKEY_ED25519,NULL,nb_key,32);
    EVP_MD_CTX *ctx=EVP_MD_CTX_new();
    bool ok=key && ctx && EVP_DigestVerifyInit(ctx,NULL,NULL,NULL,key)==1 &&
        EVP_DigestVerify(ctx,r->bytes+64,64,r->bytes,64)==1;
    EVP_MD_CTX_free(ctx);
    EVP_PKEY_free(key);
    return ok;
}
static bool valid_image(const Receipt *r,unsigned char *data,size_t size) {
    if(!authentic(r) || size!=field(r,24) || memcmp(data,"\177ELF\002\001",6) ||
       data[18]!=62 || data[19]!=0) return false;
    unsigned char *slot=data+field(r,28);
    if(memcmp(slot,r->bytes,RECORD)) return false;
    // The digest covers the entire image with the signed receipt slot zeroed.
    memset(slot,0,RECORD);
    unsigned char digest[EVP_MAX_MD_SIZE];
    unsigned n=0;
    bool ok=EVP_Digest(data,size,digest,&n,EVP_sha256(),NULL)==1 && n==32 &&
            !memcmp(digest,r->bytes+32,32);
    memcpy(slot,r->bytes,RECORD);
    return ok;
}
static void external_mode(UpdateState *v) {
    v->managed=v->automatic=v->backup=false;
    v->previous[0]=0;
    snprintf(v->status,sizeof v->status,"%s",store_dashboard()?
        "Update the store dashboard and ELF together.":"Check the dashboard installation before updating.");
}
static bool matches_live(const Receipt *r) {
    size_t size=field(r,24);
    unsigned char *data=malloc(size);
    bool ok=data && nb_read(LIVE,data,size) && valid_image(r,data,size);
    free(data);
    return ok;
}

typedef struct { unsigned char *bytes; size_t len,cap; } Sink;
static size_t append(char *p,size_t width,size_t count,void *arg) {
    Sink *s=arg;
    if(atomic_load(&cancelled) || (width && count>(s->cap-s->len)/width)) return 0;
    size_t n=width*count;
    memcpy(s->bytes+s->len,p,n);
    s->len+=n;
    return n;
}
static int progress(void *arg,curl_off_t a,curl_off_t b,curl_off_t c,curl_off_t d) {
    (void)arg;(void)a;(void)b;(void)c;(void)d;
    return atomic_load(&cancelled);
}
static bool download(const char *asset,unsigned char *buffer,size_t expected) {
    char url[256];
    int n=snprintf(url,sizeof url,"https://github.com/%s/releases/latest/download/%s",nb_repo,asset);
    if(n<0 || (size_t)n>=sizeof url) return false;
    Sink sink={buffer,0,expected};
    CURL *h=curl_easy_init();
    if(!h) return false;
    long status=0;
    bool ok=nb_https(h) && !curl_easy_setopt(h,CURLOPT_URL,url) &&
        !curl_easy_setopt(h,CURLOPT_PROTOCOLS_STR,"https") &&
        !curl_easy_setopt(h,CURLOPT_REDIR_PROTOCOLS_STR,"https") &&
        !curl_easy_setopt(h,CURLOPT_FOLLOWLOCATION,1L) &&
        !curl_easy_setopt(h,CURLOPT_MAXREDIRS,4L) &&
        !curl_easy_setopt(h,CURLOPT_CONNECTTIMEOUT,6L) &&
        !curl_easy_setopt(h,CURLOPT_TIMEOUT,expected==RECORD?15L:120L) &&
        !curl_easy_setopt(h,CURLOPT_FAILONERROR,1L) &&
        !curl_easy_setopt(h,CURLOPT_USERAGENT,"netBlocker/" NB_VERSION) &&
        !curl_easy_setopt(h,CURLOPT_XFERINFOFUNCTION,progress) &&
        !curl_easy_setopt(h,CURLOPT_NOPROGRESS,0L) &&
        !curl_easy_setopt(h,CURLOPT_WRITEFUNCTION,append) &&
        !curl_easy_setopt(h,CURLOPT_WRITEDATA,&sink) && !curl_easy_perform(h) &&
        !curl_easy_getinfo(h,CURLINFO_RESPONSE_CODE,&status) && status==200 && sink.len==expected;
    curl_easy_cleanup(h);
    return ok;
}
static bool replace(const char *path,const char *temp,const unsigned char *bytes,size_t n,mode_t mode) {
    size_t ignored;
    if(!nb_absent(temp) && (!nb_regular(temp,SIZE_MAX,&ignored) || unlink(temp))) return false;
    if(!nb_absent(path) && !nb_regular(path,SIZE_MAX,&ignored)) return false;
    unsigned char digest[EVP_MAX_MD_SIZE];
    unsigned len=0;
    if(EVP_Digest(bytes,n,digest,&len,EVP_sha256(),NULL)!=1 || len!=32 ||
       !nb_write(temp,bytes,n,mode) || !nb_matches(temp,n,digest) || rename(temp,path)) return false;
    nb_sync(ROOT);
    return true;
}
static bool save_previous(const Receipt *r) {
    size_t n=field(r,24);
    unsigned char *copy=malloc(RECORD+n);
    if(!copy) return false;
    memcpy(copy,r->bytes,RECORD);
    bool ok=nb_read(LIVE,copy+RECORD,n) && valid_image(r,copy+RECORD,n) &&
        replace(PREVIOUS,PREVIOUS ".tmp",copy,n+RECORD,0600);
    free(copy);
    return ok;
}
static bool load_previous(Channel *ch) {
    size_t n;
    if(!nb_regular(PREVIOUS,RECORD+MAX_ELF,&n) || n<=RECORD) return false;
    unsigned char *copy=malloc(n);
    if(!copy) return false;
    bool ok=nb_read(PREVIOUS,copy,n);
    if(ok) {
        memcpy(ch->previous.bytes,copy,RECORD);
        ok=valid_image(&ch->previous,copy+RECORD,n-RECORD) &&
            version(&ch->previous)<version(&ch->current);
    }
    free(copy);
    if(ok) label(ch->view.previous,&ch->previous);
    return ok;
}
static const char *check_release(Channel *ch) {
    UpdateState *v=&ch->view;
    v->available=false;
    v->latest[0]=0;
    if(!download("netBlocker.update",ch->candidate.bytes,RECORD))
        return "Cannot reach release. Check DNS, clock and GitHub assets.";
    if(!authentic(&ch->candidate)) return "Signature check failed. Keeping this version.";
    label(v->latest,&ch->candidate);
    if(version(&ch->candidate)<=version(&ch->current)) return "No newer signed release.";
    v->available=true;
    if(!managed_dashboard()) {
        external_mode(v);
        return store_dashboard()?"Update the store dashboard and ELF together.":"Check the dashboard installation before updating.";
    }
    return v->managed?"A verified release is available.":"Replace your loader copy manually to upgrade.";
}
static const char *install_release(Channel *ch,bool restore) {
    if(!managed_dashboard()) {
        external_mode(&ch->view);
        return "Dashboard managed externally or unavailable. ELF unchanged.";
    }
    const Receipt *r=restore?&ch->previous:&ch->candidate;
    if(!authentic(r) || (restore?version(r)>=version(&ch->current):version(r)<=version(&ch->current)))
        return "Unverified or unexpected version.";
    size_t n=field(r,24),prefix=restore?RECORD:0;
    unsigned char *buf=malloc(n+prefix);
    if(!buf) return "Insufficient memory. Current files are unchanged.";
    unsigned char *elf=buf+prefix;
    bool ok=restore?(nb_read(PREVIOUS,buf,n+prefix) && !memcmp(buf,r->bytes,RECORD)):
                     download("netBlocker.elf",elf,n);
    ok=ok && valid_image(r,elf,n) && !atomic_load(&cancelled);
    const char *result="Transfer or verification failed. Current ELF unchanged.";
    if(ok) {
        // Re-check the installed file after the transfer. Never update a
        // different build, even one signed by the same publisher.
        ok=managed_dashboard() && (restore?matches_live(&ch->current):save_previous(&ch->current)) &&
            managed_dashboard() &&
            replace(LIVE,LIVE ".tmp",elf,n,0755);
        result="Cannot save. Check the installed ELF and free space.";
    }
    free(buf);
    if(!ok) return result;
    ch->view.pending=true;
    ch->view.available=false;
    return "Saved. Close Media and restart the service to apply.";
}
static void *perform(void *unused) {
    (void)unused;
    const char *s;
    if(task==CHECK_NOW) {
        s=check_release(&job);
        if(job.view.available && job.view.managed && job.view.automatic && !atomic_load(&cancelled))
            s=install_release(&job,false);
    } else s=install_release(&job,task==RESTORE_OLD);
    snprintf(job.view.status,sizeof job.view.status,"%s",s);
    job.view.busy=false;
    atomic_store(&finished,true);
    return NULL;
}
static void message(const char *s) {
    snprintf(state.view.status,sizeof state.view.status,"%s",s);
}
void updates_init(int64_t now) {
    atomic_store(&cancelled,false);
    atomic_store(&finished,false);
    memset(&state,0,sizeof state);
    next_check=now+START_DELAY;
    announced[0]=0;
    if(!*nb_repo) {message("Offline build. Online updates are disabled.");return;}
    memcpy(state.current.bytes,nb_receipt,RECORD);
    char current[20];
    if(!authentic(&state.current)) {message("Invalid release signature. Updates disabled.");return;}
    label(current,&state.current);
    if(strcmp(current,NB_VERSION)) {message("Build version mismatch. Updates disabled.");return;}
    state.view.enabled=true;
    if(!managed_dashboard()) {external_mode(&state.view);return;}
    state.view.managed=matches_live(&state.current);
    state.view.backup=state.view.managed && load_previous(&state);
    char opt;
    state.view.automatic=state.view.managed && nb_read(PREFERENCE,&opt,1) && opt=='1';
    message(!state.view.managed?"Update this copy through your loader.":
        state.view.automatic?"New signed releases install automatically.":"You choose when to install new releases.");
}
static bool set_automatic(bool enabled) {
    if(!replace(PREFERENCE,PREFERENCE ".tmp",(const unsigned char *)(enabled?"1":"0"),1,0600)) {
        message("Could not save your preference.");
        return false;
    }
    state.view.automatic=enabled;
    return true;
}
bool updates_restore_preference(bool value) {
    return state.view.managed && managed_dashboard() && !started && !state.view.pending && set_automatic(value);
}
void updates_request(enum UpdateAction action) {
    UpdateState *v=&state.view;
    if(!v->enabled || started || v->pending || action==UPDATE_IDLE) return;
    if(!managed_dashboard()) external_mode(v);
    if(action==AUTO_INSTALL) {
        if(!v->managed || !set_automatic(!v->automatic)) return;
        if(!v->automatic) {
            message("Automatic installation off. We will notify you of updates.");
            return;
        }
        // Recheck Latest rather than using a previously offered version.
        action=CHECK_NOW;
    }
    if(action!=CHECK_NOW && (!v->managed ||
        !(action==INSTALL_NEW?v->available:action==RESTORE_OLD && v->backup))) return;
    // A rollback must not immediately reinstall the version just rejected.
    if(action==RESTORE_OLD && v->automatic && !set_automatic(false)) return;
    job=state;
    task=action;
    atomic_store(&finished,false);
    if(pthread_create(&worker,NULL,perform,NULL)) {message("Cannot start update worker.");return;}
    started=true;
    v->busy=true;
    message(action==CHECK_NOW?(v->automatic?"Checking and installing signed updates...":"Checking GitHub..."):
        action==RESTORE_OLD?"Verifying backup...":"Downloading and verifying...");
}
static void completed(int64_t now) {
    pthread_join(worker,NULL);
    started=false;
    state=job;
    UpdateState *v=&state.view;
    if(task==CHECK_NOW) {
        bool retry=!*v->latest || (v->automatic && v->available);
        next_check=now+(retry?RETRY_INTERVAL:CHECK_INTERVAL);
    }
    char text[160];
    if(v->pending) {
        snprintf(text,sizeof text,"%s saved. Restart the netBlocker service to apply.",
                 task==RESTORE_OLD?v->previous:v->latest);
        platform_notice(text);
    } else if(task==CHECK_NOW && v->available && strcmp(announced,v->latest)) {
        strcpy(announced,v->latest);
        snprintf(text,sizeof text,"%s available. %s",v->latest,
            store_dashboard()?"Update the store dashboard and ELF together.":
            !v->managed?"Update through your loader.":
            v->automatic?"Automatic install failed. Open Overview > Options.":
            "Open netBlocker to update now or later.");
        platform_notice(text);
    }
}
void updates_tick(int64_t now,bool allow_check) {
    if(started && atomic_load(&finished)) completed(now);
    if(allow_check && !started && state.view.enabled && !state.view.pending && now>=next_check) {
        next_check=now+RETRY_INTERVAL;
        updates_request(CHECK_NOW);
    }
}
bool updates_refresh(UpdateState *view) {
    if(!memcmp(view,&state.view,sizeof *view)) return false;
    *view=state.view;
    return true;
}
void updates_stop(void) {
    atomic_store(&cancelled,true);
    if(started) {pthread_join(worker,NULL);started=false;}
}
