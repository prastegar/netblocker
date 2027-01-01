/* Only the SDL thread renders. The network thread owns the socket and
   publishes complete validated snapshots through a single-slot mailbox. */
#define SDL_MAIN_HANDLED
#include <SDL.h>
#include "render.h"
#include "platform.h"
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static SDL_atomic_t done,mailbox,incoming;
enum { EMPTY, SNAPSHOT, OFFLINE, FINISHED };
static uint8_t payload[NB_IPC_MAX_PAYLOAD];
static nb_view_state slots[2];
/* The worker owns pending only while the mailbox is EMPTY. The main thread
   swaps pointers before returning EMPTY, so the visible slot is immutable. */
static nb_view_state *pending=&slots[0],*current=&slots[1];
static LinkStatus last_error;
static enum LinkIssue describe_failure(char *dst,size_t cap,const nb_transport *io,int code) {
    if(io->rejected) {
        snprintf(dst,cap,"Service rejected this build. Compare the build IDs.");
        return LINK_REJECTED;
    }
    enum LinkIssue issue=LINK_INTERRUPTED;
    const char *reason;
    switch(code) {
    case EACCES: case EPERM: reason="permission denied"; issue=LINK_DENIED; break;
    case ECONNREFUSED: reason="connection refused"; issue=LINK_REFUSED; break;
    case ETIMEDOUT: reason="timed out"; issue=LINK_TIMEOUT; break;
    case EPROTO: reason="incompatible data"; issue=LINK_INVALID; break;
    case ECONNRESET: reason="connection reset"; break;
    default: reason="local connection failed"; break;
    }
    snprintf(dst,cap,"%s / %s (error %d)",io->stage?io->stage:"Dashboard",reason,code);
    return issue;
}
static void stage(const char *message) {
    if(!message) return;
    int saved_errno=errno;
    char line[256];
    int n=snprintf(line,sizeof line,"Dashboard: %s\n",message);
    if(n>0) {
        size_t length=(size_t)n<sizeof line?(size_t)n:sizeof line-1;
        size_t offset=0;
        while(offset<length) {
            ssize_t written=write(STDERR_FILENO,line+offset,length-offset);
            if(written<0 && errno==EINTR) continue;
            if(written<=0) break;
            offset+=(size_t)written;
        }
    }
    errno=saved_errno;
}
static bool stopping(void) {return SDL_AtomicGet(&done)!=0;}
static int SDLCALL communicate(void *unused) {
    (void)unused;
    nb_transport io={.fd=-1,.cancelled=stopping};
    char previous[sizeof last_error.detail]={0};
    uint32_t id=1;
    Uint32 next=SDL_GetTicks();
    while(!stopping()) {
        if(SDL_AtomicGet(&mailbox)!=EMPTY) {SDL_Delay(4);continue;}
        if(!SDL_AtomicGet(&incoming) && (Sint32)(SDL_GetTicks()-next)<0) {SDL_Delay(6);continue;}
        int code;
        if(io.fd<0) {
            id=1;
            if(!nb_connect(&io)) goto offline;
        }
        unsigned char key=(unsigned char)SDL_AtomicSet(&incoming,NONE);
        nb_ipc_header h;
        if(!nb_request(&io,id,key,payload,sizeof payload,&h)) goto offline;
        if(h.kind==NB_IPC_CLOSE) {SDL_AtomicSet(&mailbox,FINISHED);break;}
        if(!++id) {errno=EPROTO;goto offline;}
        next=SDL_GetTicks()+350;
        if(h.kind==NB_IPC_UNCHANGED) continue;
        nb_ipc_reader r={payload,h.length,0};
        io.stage="Decode state";
        if(!nb_state_unpack(&r,pending)) {errno=EPROTO;goto offline;}
        bool importing=pending->dialog==WORKING || pending->dialog==TOOL_WORK;
        // The socket stays nonblocking. Only the next poll deadline changes.
        io.timeout_ms=importing?40000:3000;
        if(importing) {
            next=SDL_GetTicks();
            SDL_AtomicSet(&incoming,NONE);
        }
        previous[0]=0;
        SDL_AtomicSet(&mailbox,SNAPSHOT);
        continue;
offline:
        code=errno?errno:EIO;
        if(stopping()) break;
        last_error.issue=describe_failure(last_error.detail,sizeof last_error.detail,&io,code);
        if(strcmp(last_error.detail,previous)) {
            char diagnostic[224];
            snprintf(diagnostic,sizeof diagnostic,"Dashboard transport error %d / %s",code,last_error.detail);
            stage(diagnostic);
            snprintf(previous,sizeof previous,"%s",last_error.detail);
        }
        if(io.fd>=0) close(io.fd);
        io.fd=-1;
        next=SDL_GetTicks()+1500;
        SDL_AtomicSet(&mailbox,OFFLINE);
    }
    if(io.fd>=0) close(io.fd);
    return 0;
}

typedef struct {
    SDL_Window *window;
    SDL_Renderer *renderer;
    SDL_Texture *texture;
    int width,height;
    bool guide;
} Presenter;

static void reset_texture(Presenter *p) {
    if(p->texture) SDL_DestroyTexture(p->texture);
    p->texture=NULL;
}
static void release_renderer(Presenter *p) {
    reset_texture(p);
    if(p->renderer) SDL_DestroyRenderer(p->renderer);
    p->renderer=NULL;
}
static const uint32_t *draw(const Presenter *p,const nb_view_state *view,const LinkStatus *error) {
    return p->guide ? render_close_guide() : render_view(view,error);
}
static bool present(Presenter *p,const nb_view_state *view,const LinkStatus *error) {
    int w,h;
    if(p->renderer) {
        if(!SDL_GetRendererOutputSize(p->renderer,&w,&h)) {
            if(w<=0 || h<=0) return true;
            if(p->width!=w || p->height!=h) reset_texture(p);
            if(!p->texture) {
                p->texture=SDL_CreateTexture(p->renderer,SDL_PIXELFORMAT_RGB888,
                                             SDL_TEXTUREACCESS_STREAMING,w,h);
                p->width=w;p->height=h;
            }
            if(p->texture && render_size(w,h) &&
               !SDL_UpdateTexture(p->texture,NULL,draw(p,view,error),w*4) &&
               !SDL_RenderCopy(p->renderer,p->texture,NULL,NULL)) {
                SDL_RenderPresent(p->renderer);
                return true;
            }
        }
        stage("Accelerated presentation unavailable, using window surface");
        release_renderer(p);
    }
    SDL_Surface *screen=SDL_GetWindowSurface(p->window);
    if(!screen) return false;
    w=screen->w; h=screen->h;
    if(w<=0 || h<=0) return true;
    if(!render_size(w,h)) return false;
    SDL_Surface *source=SDL_CreateRGBSurfaceFrom((void *)draw(p,view,error),
                          w,h,32,w*4,0xff0000,0xff00,0xff,0);
    if(!source) return false;
    int result=SDL_BlitSurface(source,NULL,screen,NULL);
    SDL_FreeSurface(source);
    return !result && !SDL_UpdateWindowSurface(p->window);
}
static SDL_GameController *controller(void) {
    for(int i=0;i<SDL_NumJoysticks();i++) {
        if(!SDL_IsGameController(i)) continue;
        SDL_GameController *c=SDL_GameControllerOpen(i);
        if(c) return c;
    }
    return NULL;
}
static int button(int b) {
    switch(b) {
    case SDL_CONTROLLER_BUTTON_DPAD_UP:return UP;
    case SDL_CONTROLLER_BUTTON_DPAD_DOWN:return DOWN;
    case SDL_CONTROLLER_BUTTON_DPAD_LEFT:return LEFT;
    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT:return RIGHT;
    case SDL_CONTROLLER_BUTTON_A:return ACCEPT;
    case SDL_CONTROLLER_BUTTON_B:return BACK;
    case SDL_CONTROLLER_BUTTON_X:return SQUARE;
    case SDL_CONTROLLER_BUTTON_Y:return TRIANGLE;
    case SDL_CONTROLLER_BUTTON_LEFTSHOULDER:return PREV;
    case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER:return NEXT;
    case SDL_CONTROLLER_BUTTON_START:return OPTIONS;
    default:return NONE;
    }
}
#ifndef PS5
// Desktop shortcuts produce the same button codes as the controller.
static int shortcut(SDL_Keycode k) {
    switch(k) {
    case SDLK_LEFT:return LEFT;
    case SDLK_RIGHT:return RIGHT;
    case SDLK_UP:return UP;
    case SDLK_DOWN:return DOWN;
    case SDLK_SPACE:case SDLK_RETURN:return ACCEPT;
    case SDLK_ESCAPE:return BACK;
    case SDLK_DELETE:case SDLK_BACKSPACE:return SQUARE;
    case SDLK_F5:return TRIANGLE;
    case SDLK_PAGEUP:return PREV;
    case SDLK_TAB:case SDLK_PAGEDOWN:return NEXT;
    case SDLK_F10:return OPTIONS;
    default:return NONE;
    }
}
#endif

static int run(Presenter *presenter,bool smoke) {
    SDL_Thread *thread=SDL_CreateThread(communicate,"dashboard",NULL);
    if(!thread) {stage(SDL_GetError());return 1;}
    SDL_GameController *pad=controller();
    bool online=false,busy=false,dirty=true;
    int held=NONE,rc=smoke?1:0;
    Uint32 repeat=0;
    LinkStatus error={.issue=LINK_CONNECTING};
    while(!stopping()) {
        int mail=SDL_AtomicGet(&mailbox);
        if(mail==FINISHED) break;
        if(mail==OFFLINE || mail==SNAPSHOT) {
            if(mail==OFFLINE) {
                dirty|=online || error.issue!=last_error.issue || strcmp(error.detail,last_error.detail)!=0;
                error=last_error;
                online=busy=false;
                held=NONE;
                SDL_AtomicSet(&incoming,NONE);
            } else {
                nb_view_state *previous=current;
                current=pending;
                pending=previous;
                if(!online) stage("dashboard connected");
                online=true;
                busy=current->dialog==WORKING || current->dialog==TOOL_WORK;
                if(busy) held=NONE;
                dirty=true;
            }
            SDL_AtomicSet(&mailbox,EMPTY);
        }
        SDL_Event e;
        Uint32 now=SDL_GetTicks();
        while(SDL_PollEvent(&e)) {
            int k=NONE;
            switch(e.type) {
            case SDL_QUIT:case SDL_APP_TERMINATING: SDL_AtomicSet(&done,1);break;
            case SDL_RENDER_DEVICE_RESET:case SDL_RENDER_TARGETS_RESET:
                reset_texture(presenter);dirty=true;break;
            case SDL_WINDOWEVENT:dirty=true;held=NONE;break;
            case SDL_CONTROLLERDEVICEADDED:if(!pad) pad=controller();break;
            case SDL_CONTROLLERDEVICEREMOVED:
                if(pad && !SDL_GameControllerGetAttached(pad)){
                    SDL_GameControllerClose(pad);pad=controller();held=NONE;
                }
                break;
#ifndef PS5
            case SDL_KEYDOWN:if(!e.key.repeat) k=shortcut(e.key.keysym.sym);break;
            case SDL_KEYUP:if(held==shortcut(e.key.keysym.sym)) held=NONE;break;
#endif
            case SDL_CONTROLLERBUTTONDOWN:k=button(e.cbutton.button);break;
            case SDL_CONTROLLERBUTTONUP:if(held==button(e.cbutton.button)) held=NONE;break;
            }
            if(stopping()) break;
#ifdef PS5
            // The console owns the title lifetime. This panel is local and
            // remains interactive even when the handshake is stalled.
            if(presenter->guide) {
                if(k==BACK || k==ACCEPT) {
                    presenter->guide=false;
                    dirty=true;
                    stage("close guide dismissed");
                }
                continue;
            }
            if(k==BACK && (!online || busy || current->dialog==NORMAL)) {
                held=NONE;
                presenter->guide=true;
                dirty=true;
                stage("close guide opened");
                continue;
            }
            if(!online || busy) continue;
#else
            if(!online || busy) {
                if(k==BACK) {SDL_AtomicSet(&done,1);break;}
                continue;
            }
#endif
            if(k==NONE) continue;
            if(k>=UP && k<=RIGHT) {held=k;repeat=now+420;}
            SDL_AtomicCAS(&incoming,NONE,k);
        }
        if(stopping()) break;
        if(online && !busy && held && (Sint32)(now-repeat)>=0) {
            SDL_AtomicCAS(&incoming,NONE,held);repeat=now+120;
        }
        if(dirty) {
            if(!present(presenter,online?current:NULL,&error)) {rc=1;break;}
            dirty=false;
        }
        if(smoke && online) {rc=0;break;}
        if(smoke && now>5000) break;
        SDL_Delay(10);
    }
    SDL_AtomicSet(&done,1);
    stage("joining transport");
    SDL_WaitThread(thread,NULL);
    stage("transport stopped");
    if(pad) {stage("closing controller");SDL_GameControllerClose(pad);}
    stage("controller cleanup complete");
    return rc;
}
#ifdef PS5
static int application(void) {
    const bool smoke=false;
    int width=1920,height=1080,flags=SDL_WINDOW_FULLSCREEN_DESKTOP|SDL_WINDOW_ALLOW_HIGHDPI;
    const char *mapping="/app0/assets/gamecontrollerdb.txt";
#else
int main(int argc,char **argv) {
    bool smoke=argc==2 && !strcmp(argv[1],"--smoke");
    const int width=1280,height=720,flags=SDL_WINDOW_RESIZABLE|SDL_WINDOW_ALLOW_HIGHDPI;
    const char *mapping="native/gamecontrollerdb.txt";
#endif
    SDL_SetMainReady();
    int netrc=net_start();
    if(netrc) {
        char error[80];
        snprintf(error,sizeof error,"network init failed (%d)",netrc);
        stage(error);
        return 1;
    }
    int rc=1;
    if(!SDL_Init(SDL_INIT_VIDEO|SDL_INIT_GAMECONTROLLER|SDL_INIT_TIMER)) {
        SDL_ShowCursor(SDL_DISABLE);
        if(access(mapping,R_OK)==0) SDL_GameControllerAddMappingsFromFile(mapping);
#ifdef PS5
        SDL_DisplayMode mode;
        if(!SDL_GetDesktopDisplayMode(0,&mode) && mode.w>0 && mode.h>0) {
            width=mode.w; height=mode.h;
        }
#endif
        Presenter p={0};
        p.window=SDL_CreateWindow("netBlocker",0,0,width,height,flags);
#ifdef PS5
        if(!p.window) p.window=SDL_CreateWindow("netBlocker",0,0,1920,1080,SDL_WINDOW_FULLSCREEN);
#endif
        if(p.window) {
            p.renderer=SDL_CreateRenderer(p.window,-1,SDL_RENDERER_ACCELERATED);
            if(!p.renderer) stage("Using SDL window surface");
            rc=run(&p,smoke);
            if(rc) stage(SDL_GetError());
            stage("releasing graphics");
            release_renderer(&p);
            render_free();
            stage("destroying window");
            SDL_DestroyWindow(p.window);
        }
    }
    if(rc) stage(SDL_GetError());
    stage("SDL shutdown");
    SDL_Quit();
    stage("network shutdown");
    net_stop();
#ifndef PS5
    stage("returning from main");
#endif
    return rc;
}
#ifdef PS5
int main(void) {
    (void)application();
    // Never return through the native title CRT. Only the shell terminates
    // this process. No active rendering or network work remains here.
    stage("waiting for system closure");
    for(;;) sleep(1);
}
#endif
