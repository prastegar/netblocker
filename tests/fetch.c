#include "ui.h"
#include <curl/curl.h>
#include <stdlib.h>
#include <string.h>
static bool cancel(void) {return true;}
int main(int argc,char **argv) {
    if(argc!=2 || curl_global_init(CURL_GLOBAL_DEFAULT))return 2;
    char err[200];
    char *bytes=fetch_list_interruptible(argv[1],true,err,sizeof err,getenv("NB_CANCEL")?cancel:NULL);
    int rc=bytes?0:1;
    if(bytes)fputs(bytes,stdout);else fputs(err,stderr);
    free(bytes);curl_global_cleanup();return rc;
}
