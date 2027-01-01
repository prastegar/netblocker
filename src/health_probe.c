#include "health_probe.h"
#include <arpa/inet.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdatomic.h>
#include <string.h>

// The connected UDP socket holds its ephemeral port until finish. Compare
// the full question (including ID, name, class and type) once, before the
// listener mutates it. The idle hot path takes no lock.
static pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
static atomic_bool pending;
static struct {
    int family;
    uint16_t port;
    int64_t start;
    unsigned char bytes[300];
    size_t len;
    bool seen;
} active;

static uint16_t local_port(const struct sockaddr_storage *addr,socklen_t size) {
    if(addr->ss_family==AF_INET && size>=sizeof(struct sockaddr_in)) {
        const struct sockaddr_in *v4=(const struct sockaddr_in *)addr;
        if(v4->sin_addr.s_addr==htonl(INADDR_LOOPBACK)) return v4->sin_port;
    }
    if(addr->ss_family==AF_INET6 && size>=sizeof(struct sockaddr_in6)) {
        const struct sockaddr_in6 *v6=(const struct sockaddr_in6 *)addr;
        const struct in6_addr loop=IN6ADDR_LOOPBACK_INIT;
        if(!memcmp(&v6->sin6_addr,&loop,sizeof loop)) return v6->sin6_port;
    }
    return 0;
}
bool health_probe_begin(int fd,const unsigned char *query,size_t len,int64_t now) {
    struct sockaddr_storage addr={0};
    socklen_t size=sizeof addr;
    if(!query || !len || len>sizeof active.bytes || getsockname(fd,(struct sockaddr *)&addr,&size)) return false;
    uint16_t port=local_port(&addr,size);
    if(!port) return false;
    pthread_mutex_lock(&lock);
    bool ok=!active.family;
    if(ok) {
        active.family=addr.ss_family;
        active.port=port;
        active.start=now;
        active.len=len;
        memcpy(active.bytes,query,len);
        atomic_store(&pending,true);
    }
    pthread_mutex_unlock(&lock);
    return ok;
}
bool health_probe_match(const struct sockaddr_storage *client,socklen_t size,
                        const unsigned char *query,size_t len,int64_t now) {
    if(!atomic_load(&pending)) return false;
    pthread_mutex_lock(&lock);
    bool match=atomic_load(&pending) && now>=active.start && now-active.start<HEALTH_TIMEOUT_MS &&
        client->ss_family==active.family && local_port(client,size)==active.port &&
        len==active.len && !memcmp(active.bytes,query,len);
    if(match) {
        active.seen=true;
        atomic_store(&pending,false);
    }
    pthread_mutex_unlock(&lock);
    return match;
}
bool health_probe_finish(void) {
    pthread_mutex_lock(&lock);
    bool seen=active.seen;
    atomic_store(&pending,false);
    memset(&active,0,sizeof active);
    pthread_mutex_unlock(&lock);
    return seen;
}
void health_probe_reset(int family) {
    pthread_mutex_lock(&lock);
    if(active.family==family) {
        active.seen=false;
        atomic_store(&pending,false);
    }
    pthread_mutex_unlock(&lock);
}
