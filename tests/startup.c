// Host-only fault injection for the integrated executable. These wrappers
// are linked by the Linux test target only, never by the release build.
#include "net.h"
#include <errno.h>
#include <netinet/in.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <unistd.h>

int __real_net_start(void);
int __wrap_net_start(void) {
    if(getenv("NB_SIMULATE_STARTUP") && access("network-ready",F_OK)) return -42;
    return __real_net_start();
}

int __real_bind(int,const struct sockaddr *,socklen_t);
int __wrap_bind(int fd,const struct sockaddr *addr,socklen_t length) {
    if(getenv("NB_SIMULATE_STARTUP") && addr->sa_family==AF_INET &&
       ((const struct sockaddr_in *)addr)->sin_port==htons(DNS_PORT) && access("allow-bind",F_OK)) {
        errno=EACCES;
        return -1;
    }
    return __real_bind(fd,addr,length);
}
