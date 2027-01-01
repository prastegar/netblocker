#include "health_probe.h"
#include <assert.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdio.h>
#include <unistd.h>

static void exercise(int family) {
    int fd=socket(family,SOCK_DGRAM,0);
    assert(fd>=0);
    struct sockaddr_in v4={.sin_family=AF_INET,.sin_addr={htonl(INADDR_LOOPBACK)}};
    struct sockaddr_in6 v6={.sin6_family=AF_INET6,.sin6_addr=IN6ADDR_LOOPBACK_INIT};
    assert(!bind(fd,family==AF_INET?(struct sockaddr *)&v4:(struct sockaddr *)&v6,
                 family==AF_INET?sizeof v4:sizeof v6));
    struct sockaddr_storage src={0};
    socklen_t len=sizeof src;
    assert(!getsockname(fd,(struct sockaddr *)&src,&len));
    struct sockaddr_storage other=src;
    if(family==AF_INET) ((struct sockaddr_in *)&other)->sin_port^=1;
    else ((struct sockaddr_in6 *)&other)->sin6_port^=1;
    unsigned char packet[]={42,18,1,0,0,1,0,0,0,0,0,0,1,'a',0,0,1,0,1};
    assert(health_probe_begin(fd,packet,sizeof packet,100));
    assert(!health_probe_begin(fd,packet,sizeof packet,101));
    assert(!health_probe_match(&other,len,packet,sizeof packet,101));
    assert(!health_probe_match(&src,len,packet,sizeof packet-1,101));
    for(size_t i=0;i<sizeof packet;i++) {
        packet[i]^=1;
        assert(!health_probe_match(&src,len,packet,sizeof packet,101));
        packet[i]^=1;
    }
    health_probe_reset(family==AF_INET?AF_INET6:AF_INET);
    assert(health_probe_match(&src,len,packet,sizeof packet,102));
    assert(!health_probe_match(&src,len,packet,sizeof packet,103));
    assert(health_probe_finish());
    assert(health_probe_begin(fd,packet,sizeof packet,200));
    assert(!health_probe_match(&src,len,packet,sizeof packet,200+HEALTH_TIMEOUT_MS));
    assert(!health_probe_finish());
    assert(health_probe_begin(fd,packet,sizeof packet,300));
    health_probe_reset(family);
    assert(!health_probe_match(&src,len,packet,sizeof packet,301));
    assert(!health_probe_finish());
    assert(health_probe_begin(fd,packet,sizeof packet,400));
    assert(!health_probe_finish());
    assert(!health_probe_match(&src,len,packet,sizeof packet,401));
    close(fd);
}
int main(void) {
    exercise(AF_INET);
    exercise(AF_INET6);
    puts("PASS health probes match one exact local packet, expire and reset on listener loss");
}
