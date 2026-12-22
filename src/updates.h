#ifndef NB_UPDATES_H
#define NB_UPDATES_H
#include "net.h"
enum UpdateAction { UPDATE_IDLE, CHECK_NOW, INSTALL_NEW, RESTORE_OLD, AUTO_CHECK };
typedef struct {
    bool enabled, automatic, managed, available, backup, pending, busy;
    char latest[20], previous[20], status[128];
} UpdateState;

// Called only by the dashboard thread. Network work runs separately.
void updates_init(void);
void updates_open(void);
void updates_request(enum UpdateAction action);
bool updates_refresh(UpdateState *view);
void updates_stop(void);
#endif
