#include "display.h"
#include <assert.h>
#include <errno.h>
#include <sys/socket.h>
#include <unistd.h>
#include <time.h>
#include <stdio.h>
static bool stop(void) {return true;}
int main(void) {
    int fd[2]; char byte;
    assert(socketpair(AF_UNIX,SOCK_STREAM,0,fd)==0);
    nb_transport rx={.fd=fd[0]},tx={.fd=fd[1]};
    assert(nb_timeouts(&rx,1) && nb_timeouts(&tx,3));
    assert(rx.timeout_ms==1000 && tx.timeout_ms==3000);
    assert(!nb_recv(&rx,&byte,1) && errno==ETIMEDOUT);
    rx.cancelled=stop;
    assert(!nb_recv(&rx,&byte,1) && errno==ECANCELED);
    assert(nb_send(&tx,"x",1));
    rx.cancelled=NULL;
    assert(nb_recv(&rx,&byte,1) && byte=='x');
    close(fd[1]);
    assert(!nb_recv(&rx,&byte,1) && errno==ECONNRESET);
    close(fd[0]);
    puts("PASS timeout, cancellation, receive and peer closure");
}
