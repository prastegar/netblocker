#include "platform.h"
#include <stdio.h>
#ifdef PS5
int sceNetInit(void);
int sceNetTerm(void);
int sceNetPoolCreate(const char *,int,int);
int sceNetPoolDestroy(int);
static int pool=-1;
static int initialized;
int net_start(void) {
    if(initialized) return 0;
    int rc=sceNetInit();
    if(rc!=0) return rc;
    pool=sceNetPoolCreate("netBlocker",256*1024,0);
    if(pool<0) {sceNetTerm(); return pool;}
    initialized=1;
    return 0;
}
void net_stop(void) {
    if(!initialized) return;
    initialized=0;
    if(pool>=0) {
        int rc=sceNetPoolDestroy(pool);
        pool=-1;
        if(rc) fprintf(stderr,"netBlocker: sceNetPoolDestroy: %d\n",rc);
    }
    int rc=sceNetTerm();
    if(rc) fprintf(stderr,"netBlocker: sceNetTerm: %d\n",rc);
}
#else
int net_start(void) { return 0; }
void net_stop(void) {}
#endif

#ifdef NB_BUNDLE
#ifdef PS5
// Same notification layout used by the SDK's elfldr.
typedef struct { char reserved[45],message[3075]; } Notice;
int sceKernelSendNotificationRequest(int,Notice *,size_t,int);
#endif
void platform_notice(const char *text) {
    fprintf(stderr,"netBlocker: %s\n",text);
#ifdef PS5
    Notice n={0};
    snprintf(n.message,sizeof n.message,"netBlocker " NB_VERSION "\n%s",text);
    (void)sceKernelSendNotificationRequest(0,&n,sizeof n,0);
#endif
}
#endif
