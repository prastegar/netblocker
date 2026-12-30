#ifndef NB_UPDATES_H
#define NB_UPDATES_H
#include "net.h"
enum UpdateAction { UPDATE_IDLE, CHECK_NOW, INSTALL_NEW, RESTORE_OLD, AUTO_INSTALL };
typedef struct {
    bool enabled, automatic, managed, available, backup, pending, busy;
    char latest[20], previous[20], status[128];
} UpdateState;

// Called only by the dashboard thread. Network work runs separately.
void updates_init(int64_t now);
void updates_tick(int64_t now,bool allow_check);
void updates_request(enum UpdateAction action);
bool updates_restore_preference(bool);
bool updates_refresh(UpdateState *view);
void updates_stop(void);
#endif
