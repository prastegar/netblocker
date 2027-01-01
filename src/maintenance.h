#ifndef NB_MAINTENANCE_H
#define NB_MAINTENANCE_H
#include "ui.h"
bool maintenance_tick(UI *,int64_t,time_t);
void maintenance_stop(void);
enum HealthOutcome {
    HEALTH_UNTESTED, HEALTH_POLICY, HEALTH_UNAVAILABLE, HEALTH_SKIPPED,
    HEALTH_TIMEOUT, HEALTH_INVALID, HEALTH_NO_ADDRESS, HEALTH_RCODE, HEALTH_ANSWER
};
typedef struct { enum HealthOutcome outcome; int elapsed,rcode; } HealthResult;
typedef struct {
    HealthResult upstream,local;
    int64_t completed;
    unsigned revision,session;
    int dns4_error,dns6_error;
    char resolver[IP_TEXT],test[64];
} HealthReport;
void health_check(const Config *,const Status *,HealthReport *);
bool health_current(const HealthReport *,const UI *,int64_t);
void health_text(const HealthReport *,char [128],char [128]);
#endif
