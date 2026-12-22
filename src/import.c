#include "ui.h"
#include "https.h"
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

typedef struct { char *data; size_t len; } Buffer;
static size_t append(char *data,size_t size,size_t count,void *arg) {
    Buffer *b=arg;
    if(size && count>(MAX_BYTES-b->len)/size) return 0;
    size_t n=size*count;
    memcpy(b->data+b->len,data,n);
    b->len+=n;
    return n;
}
typedef bool (*Cancel)(void);
static int progress(void *opaque,curl_off_t total,curl_off_t done,curl_off_t up,curl_off_t sent) {
    (void)total; (void)done; (void)up; (void)sent;
    Cancel check=*(Cancel *)opaque;
    return check();
}
char *fetch_list(const char *source,bool remote,char *err,size_t cap) {
    return fetch_list_interruptible(source,remote,err,cap,NULL);
}
char *fetch_list_interruptible(const char *source,bool remote,char *err,size_t cap,Cancel check) {
    Buffer b={malloc(MAX_BYTES+1),0};
    if(!b.data) {snprintf(err,cap,"Not enough memory");return NULL;}
    bool ok=false;
    snprintf(err,cap,"Cannot read file. Check the path and 12 MiB limit.");
    if(remote && is_remote(source)) {
        CURL *h=curl_easy_init();
        if(h) {
            curl_easy_setopt(h,CURLOPT_URL,source);
            curl_easy_setopt(h,CURLOPT_FOLLOWLOCATION,0L);
            curl_easy_setopt(h,CURLOPT_FAILONERROR,1L);
            curl_easy_setopt(h,CURLOPT_CONNECTTIMEOUT,6L);
            curl_easy_setopt(h,CURLOPT_TIMEOUT,25L);
            curl_easy_setopt(h,CURLOPT_WRITEFUNCTION,append);
            curl_easy_setopt(h,CURLOPT_WRITEDATA,&b);
            curl_easy_setopt(h,CURLOPT_USERAGENT,"netBlocker/" NB_VERSION);
            CURLcode rc=CURLE_SSL_CACERT_BADFILE;
            if(nb_https(h)) {
                if(check && (curl_easy_setopt(h,CURLOPT_XFERINFOFUNCTION,progress) ||
                             curl_easy_setopt(h,CURLOPT_XFERINFODATA,&check) ||
                             curl_easy_setopt(h,CURLOPT_NOPROGRESS,0L)))
                    rc=CURLE_FAILED_INIT;
                else rc=curl_easy_perform(h);
            }
            long status=0;
            curl_easy_getinfo(h,CURLINFO_RESPONSE_CODE,&status);
            ok=rc==CURLE_OK && status==200;
            if(!ok) snprintf(err,cap,"HTTPS %ld: %s",status,rc?curl_easy_strerror(rc):"Use the direct file URL");
            curl_easy_cleanup(h);
        } else snprintf(err,cap,"HTTPS initialization failed");
    } else if(!remote) {
        struct stat st;
        if(!lstat(source,&st) && S_ISREG(st.st_mode) && st.st_size<=MAX_BYTES) {
            FILE *f=fopen(source,"rb");
            if(f) {
                b.len=fread(b.data,1,MAX_BYTES+1,f);
                ok=!ferror(f) && b.len<=MAX_BYTES;
                fclose(f);
            }
        }
    }
    if(ok) {
        b.data[b.len]=0;
        if(!b.len || memchr(b.data,0,b.len) || b.data[strspn(b.data," \t\r\n")]=='<') {
            snprintf(err,cap,"Expected plain text with at least one domain");
            ok=false;
        }
    }
    if(!ok) {free(b.data);return NULL;}
    return b.data;
}
