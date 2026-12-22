/* Host-only injection point. Drive the real SDL queue from a test pipe. */
#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <poll.h>
#include <unistd.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <errno.h>

int __real_connect(int,const struct sockaddr *,socklen_t);
int __wrap_connect(int fd,const struct sockaddr *dest,socklen_t size) {
    if(getenv("NB_DENY_CONNECT") && dest->sa_family==AF_INET) {
        errno=EACCES;
        return -1;
    }
    return __real_connect(fd,dest,size);
}

int __real_SDL_PollEvent(SDL_Event *event);
int __wrap_SDL_PollEvent(SDL_Event *event) {
    struct pollfd control={.fd=STDIN_FILENO,.events=POLLIN};
    if(poll(&control,1,0)>0 && (control.revents&POLLIN)) {
        char command;
        if(read(control.fd,&command,1)==1) {
            SDL_Event e={0};
            switch(command) {
            case 'A': e.type=SDL_CONTROLLERBUTTONDOWN;
                      e.cbutton.button=SDL_CONTROLLER_BUTTON_A; break;
            case 'B': e.type=SDL_CONTROLLERBUTTONDOWN;
                      e.cbutton.button=SDL_CONTROLLER_BUTTON_B; break;
            case 'T': e.type=SDL_APP_TERMINATING; break;
            default: abort();
            }
            if(SDL_PushEvent(&e)!=1) abort();
        }
    }
    return __real_SDL_PollEvent(event);
}
