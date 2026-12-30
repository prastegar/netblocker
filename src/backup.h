#ifndef NB_BACKUP_H
#define NB_BACKUP_H
#include "net.h"
#define BACKUP_PATH ROOT "/settings.nbb"
bool backup_export(const Config *,bool);
bool backup_restore(Config *,bool *);
#endif
