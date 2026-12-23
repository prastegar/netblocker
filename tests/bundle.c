#include "bundle.h"
#include "updates.h"
#include "platform.h"
#include "ui.h"
#include <curl/curl.h>
#include <stdlib.h>
#include <string.h>

static UpdateState view;
static int64_t now;
void platform_notice(const char *text) {printf("NOTICE %s\n",text);}
static void wait_for_update(void) {
    do {
        updates_tick(now,false);
        updates_refresh(&view);
        if(view.busy) nanosleep(&(struct timespec){0,10000000},NULL);
    } while(view.busy);
    puts(view.status);
}
int main(int argc,char **argv) {
    if(argc!=2 || !init_dirs()) return 2;
    if(!strcmp(argv[1],"install")) return install_app()?0:1;
    if(curl_global_init(CURL_GLOBAL_DEFAULT)) return 3;
    updates_init(now);
    if(!strcmp(argv[1],"list")) {
        char err[200];
        char *data=fetch_list("https://lists.example.org/list",true,err,sizeof err);
        if(!data) {puts(err);return 1;}
        puts(data);
        free(data);
    } else {
        for(const char *p=argv[1];*p;p++) {
            switch(*p) {
            case 'o':updates_tick(now,true);break;
            case 's':now+=30000;updates_tick(now,true);break;
            case 'd':now+=30000;updates_tick(now,false);break;
            case 'h':now+=12*60*60*1000;updates_tick(now,true);break;
            case 't':now+=30*60*1000;updates_tick(now,true);break;
            case 'c':updates_request(CHECK_NOW);break;
            case 'i':updates_request(INSTALL_NEW);break;
            case 'r':updates_request(RESTORE_OLD);break;
            case 'a':updates_request(AUTO_INSTALL);break;
            default:return 4;
            }
            wait_for_update();
        }
        printf("enabled=%d managed=%d available=%d previous=%d pending=%d automatic=%d\n",
               view.enabled,view.managed,view.available,view.backup,view.pending,view.automatic);
    }
    updates_stop();
    curl_global_cleanup();
    return 0;
}
