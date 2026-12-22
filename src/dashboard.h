#ifndef NETBLOCKER_DASHBOARD_H
#define NETBLOCKER_DASHBOARD_H
#include "net.h"

bool dashboard_start(const Status *initial);
void dashboard_publish(const Status *current);
void dashboard_stop(void);
int dashboard_error(void);
const char *dashboard_handshake(void);
const char *dashboard_failure_stage(void);
void dns_retry_now(void);
#endif
