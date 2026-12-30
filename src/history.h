#ifndef NB_HISTORY_H
#define NB_HISTORY_H
#include "net.h"
// DNS thread owns the counters. Only immutable snapshots cross to the writer.
void history_load(const Config *,Status *);
void history_checkpoint(const Config *,const Status *,int64_t,bool);
#endif
