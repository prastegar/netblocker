// Test sink for the same status snapshots consumed by the dashboard worker.
// The test runner receives only counters on its private stdout pipe.
#include "dashboard.h"
#include "platform.h"

void platform_notice(const char *text) {
    FILE *f=fopen("profile-notices.txt","a");
    if(f) {fprintf(f,"%s\n",text);fclose(f);}
}

void dashboard_publish(const Status *s) {
    printf("%u %u %u %u %u %u %u %u %u %u %u %u %u\n",s->revision,s->errors,s->count,
           s->blocked,s->failed,s->session,s->manual,s->detector,
           s->games[0].queries,s->games[0].denied,s->games[0].routed,
           s->games[1].queries,s->games[0].seconds);
    fflush(stdout);
}
bool dashboard_start(const Status *initial) {
    dashboard_publish(initial);
    return true;
}
void dashboard_stop(void) {}

const char *dashboard_handshake(void) { return "test sink"; }
int dashboard_error(void) { return 0; }
const char *dashboard_failure_stage(void) { return "test sink"; }
