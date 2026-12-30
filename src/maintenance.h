#ifndef NB_MAINTENANCE_H
#define NB_MAINTENANCE_H
#include "ui.h"
bool maintenance_tick(UI *,int64_t,time_t);
void maintenance_stop(void);
void health_check(const Config *,const Status *,char [128],char [128]);
#endif
