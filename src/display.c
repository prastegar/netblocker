#include "display.h"
#include "pairing.h"
#include <errno.h>
#include <poll.h>
#include <fcntl.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <time.h>

static int64_t now_ms(void) {
    struct timespec ts;
    if(clock_gettime(CLOCK_MONOTONIC,&ts)) return -1;
    return (int64_t)ts.tv_sec*1000+ts.tv_nsec/1000000;
}
static bool ready(nb_transport *io,short events,int64_t deadline) {
    for(;;) {
        if(io->cancelled && io->cancelled()) {errno=ECANCELED;return false;}
        int64_t now=now_ms();
        if(now<0) return false;
        if(now>=deadline) {errno=ETIMEDOUT;return false;}
        int64_t left=deadline-now;
        struct pollfd p={.fd=io->fd,.events=events};
        int rc=poll(&p,1,(int)(left>100?100:left));
        if(rc<0 && errno==EINTR) continue;
        if(rc<0) return false;
        if(rc && (p.revents&POLLNVAL)) {errno=EBADF;return false;}
        if(rc) return true;
    }
}
bool nb_timeouts(nb_transport *io,int seconds) {
    if(seconds<=0 || seconds>3600) {errno=EINVAL;return false;}
#if defined(SO_NOSIGPIPE) && !defined(MSG_NOSIGNAL)
    io->stage="Socket options";
    int yes=1;
    if(setsockopt(io->fd,SOL_SOCKET,SO_NOSIGPIPE,&yes,sizeof yes)) return false;
#endif
#if defined(PS5) && !defined(NB_BUNDLE)
    // Native titles use the socket option for nonblocking I/O. The
    // background ELF and desktop use the standard descriptor flags.
#ifndef SO_NBIO
#define SO_NBIO 0x1200
#endif
    io->stage="Set socket nonblocking";
    int nonblocking=1;
    if(setsockopt(io->fd,SOL_SOCKET,SO_NBIO,&nonblocking,sizeof nonblocking)) return false;
#else
    io->stage="Read socket flags";
    int flags=fcntl(io->fd,F_GETFL,0);
    if(flags<0) return false;
    io->stage="Set socket flags";
    if(!(flags&O_NONBLOCK) && fcntl(io->fd,F_SETFL,flags|O_NONBLOCK)<0) return false;
#endif
    io->timeout_ms=seconds*1000;
    return true;
}
static bool transfer(nb_transport *io,void *data,size_t size,bool writing) {
    unsigned char *p=data;
    int64_t start=now_ms();
    if(start<0) return false;
    int flags=0;
#ifdef MSG_NOSIGNAL
    flags=MSG_NOSIGNAL;
#endif
    while(size) {
        if(!ready(io,writing?POLLOUT:POLLIN,start+io->timeout_ms)) return false;
        ssize_t n=writing?send(io->fd,p,size,flags):recv(io->fd,p,size,0);
        if(n<0 && (errno==EINTR || errno==EAGAIN || errno==EWOULDBLOCK)) continue;
        if(n<0) return false;
        if(!n) {errno=ECONNRESET;return false;}
        p+=n;size-=(size_t)n;
    }
    return true;
}
bool nb_send(nb_transport *io,const void *data,size_t size) {return transfer(io,(void *)data,size,true);}
bool nb_recv(nb_transport *io,void *data,size_t size) {return transfer(io,data,size,false);}
static bool invalid(void) { errno=EPROTO; return false; }

bool nb_header(nb_transport *io,nb_ipc_header *h) {
    uint8_t raw[NB_IPC_HEADER_SIZE];
    if(!nb_recv(io,raw,sizeof raw)) return false;
    return nb_ipc_header_read(raw,sizeof raw,h) || invalid();
}

bool nb_message(nb_transport *io,uint16_t kind,uint32_t id,const void *payload,size_t size) {
    if(size>NB_IPC_MAX_PAYLOAD || (size && !payload)) return invalid();
    nb_ipc_header h={kind,(uint32_t)size,id};
    uint8_t buf[NB_IPC_HEADER_SIZE+80];
    if(!nb_ipc_header_write(buf,sizeof buf,&h)) return invalid();
    // Coalesce small messages so a single button doesn't wait on delayed ACK.
    if(size<=sizeof buf-NB_IPC_HEADER_SIZE) {
        if(size) memcpy(buf+NB_IPC_HEADER_SIZE,payload,size);
        return nb_send(io,buf,NB_IPC_HEADER_SIZE+size);
    }
    return nb_send(io,buf,NB_IPC_HEADER_SIZE) && nb_send(io,payload,size);
}

bool nb_pair(nb_transport *io,bool server) {
    // Keep the embedded build marker for the release verifier. It is always
    // inside an NBIP HELLO. A raw marker is never a valid request.
    static const char hello[]="NBD1" NB_PAIR_TOKEN;
    nb_ipc_header h;
    io->rejected=false;
    io->stage="Send handshake";
    if(!server && !nb_message(io,NB_IPC_HELLO,0,hello,sizeof hello)) return false;
    io->stage="Read handshake";
    if(!nb_header(io,&h)) return false;
    if(h.request_id!=0) return invalid();
    if(!server) {
        if(h.kind==NB_IPC_ERROR && !h.length) {
            io->rejected=true;
            errno=EACCES;
            return false;
        }
        return (h.kind==NB_IPC_HELLO_ACK && !h.length) || invalid();
    }
    if(h.kind!=NB_IPC_HELLO || h.length!=sizeof hello) return invalid();
    unsigned char buf[sizeof hello];
    if(!nb_recv(io,buf,sizeof buf)) return false;
    unsigned diff=0;
    for(size_t i=0;i<sizeof buf;i++) diff|=buf[i]^(unsigned char)hello[i];
    if(diff) {
        io->rejected=true;
        (void)nb_message(io,NB_IPC_ERROR,0,NULL,0);
        errno=EACCES;
        return false;
    }
    return nb_message(io,NB_IPC_HELLO_ACK,0,NULL,0);
}

bool nb_input(nb_transport *io,uint32_t id,unsigned char *key) {
    nb_ipc_header h;
    if(!nb_header(io,&h)) return false;
    if(!id || h.request_id!=id) return invalid();
    if(h.kind==NB_IPC_STATE_REQUEST && !h.length) {*key=NONE;return true;}
    if(h.kind!=NB_IPC_COMMAND || h.length!=1) return invalid();
    if(!nb_recv(io,key,1)) return false;
    return (*key>NONE && *key<=OPTIONS) || invalid();
}

bool nb_request(nb_transport *io,uint32_t id,unsigned char key,void *payload,size_t capacity,
                nb_ipc_header *reply) {
    if(!id || key>OPTIONS || !reply || !payload) return invalid();
    io->stage="State exchange";
    if(!nb_message(io,key?NB_IPC_COMMAND:NB_IPC_STATE_REQUEST,id,&key,key?1:0) ||
       !nb_header(io,reply)) return false;
    if(reply->request_id!=id) return invalid();
    if(reply->kind==NB_IPC_CLOSE || reply->kind==NB_IPC_UNCHANGED)
        return (!reply->length && (id!=1 || reply->kind!=NB_IPC_UNCHANGED)) || invalid();
    if(reply->kind!=NB_IPC_STATE || !reply->length || reply->length>capacity)
        return invalid();
    return nb_recv(io,payload,reply->length);
}
bool nb_connect(nb_transport *io) {
    struct sockaddr_in dest={.sin_family=AF_INET,.sin_port=htons(NB_DISPLAY_PORT),
                             .sin_addr={htonl(INADDR_LOOPBACK)}};
#if defined(__FreeBSD__) || defined(__APPLE__) || defined(PS5)
    dest.sin_len=sizeof dest;
#endif
    io->rejected=false;
    io->stage="Open socket";
    if(io->fd>=0) {errno=EISCONN;return false;}
    io->fd=socket(AF_INET,SOCK_STREAM,0);
    if(io->fd<0) return false;
    if(nb_timeouts(io,3)) {
        io->stage="Read clock";
        int64_t start=now_ms();
        if(start>=0) {
            io->stage="Connect";
            int rc=connect(io->fd,(struct sockaddr *)&dest,sizeof dest);
            if(rc<0 && (errno==EINPROGRESS || errno==EINTR || errno==EWOULDBLOCK)) {
                io->stage="Wait for connect";
                if(ready(io,POLLOUT,start+io->timeout_ms)) {
                    int error=0; socklen_t len=sizeof error;
                    io->stage="Read socket status";
                    rc=getsockopt(io->fd,SOL_SOCKET,SO_ERROR,&error,&len);
                    if(!rc && error) {io->stage="Connect";errno=error;rc=-1;}
                }
            }
            if(!rc && nb_pair(io,false)) return true;
        }
    }
    int saved=errno;
    close(io->fd);
    io->fd=-1;
    errno=saved;
    return false;
}
