#include "net.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>
int main(void) {
    static Config c;
    defaults(&c);
    assert(init_dirs());
    char *data=malloc(MAX_BYTES+1);
    assert(data);
    size_t off=0;
    for(unsigned i=0;i<MAX_DOMAINS;i++)
        off+=(size_t)snprintf(data+off,MAX_BYTES-off,"d%u.example.net\n",i);
    unsigned skipped;
    assert(import_list(&c,"large.txt",false,data,-1,&skipped));
    free(data);
    assert(!skipped && c.lists[0].count==MAX_DOMAINS);
    Policy *p=compile_policy(&c);
    assert(p);
    for(unsigned i=0;i<MAX_DOMAINS;i+=13) {
        char s[64];snprintf(s,sizeof s,"sub.d%u.example.net",i);
        assert(decide(p,s)==IMPORTED);
    }
    assert(decide(p,"d300000.example.net")==PASS);
    release_policy(p);
    puts("PASS  300,000-entry list and subdomain matching");
}
