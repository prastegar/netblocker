/* Compile the console-only ownership logic against deterministic test calls. */
#include "platform.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static int init_result, pool_result, initialized, pools;
int sceNetInit(void) {
    assert(!initialized);
    if(!init_result) initialized++;
    return init_result;
}
int sceNetTerm(void) {
    assert(initialized==1 && !pools);
    initialized--;
    return 0;
}
int sceNetPoolCreate(const char *name,int size,int flags) {
    assert(initialized==1 && !pools);
    assert(!strcmp(name,"netBlocker") && size>0 && !flags);
    if(pool_result>=0) pools++;
    return pool_result;
}
int sceNetPoolDestroy(int handle) {
    assert(initialized==1 && pools==1 && handle==pool_result);
    pools--;
    return 0;
}
int main(void) {
    net_stop();
    init_result=-7;
    assert(net_start()==-7);
    net_stop();
    init_result=0;
    pool_result=-5;
    assert(net_start()==-5);
    net_stop();
    assert(!initialized && !pools);
    for(int id=0;id<2;id++) {
        pool_result=id;
        assert(!net_start() && !net_start());
        net_stop();
        net_stop();
        assert(!initialized && !pools);
    }
    puts("PASS simulated console network startup, partial failure and teardown order");
}
