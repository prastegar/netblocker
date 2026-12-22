#ifndef NB_DIAGNOSTICS_H
#define NB_DIAGNOSTICS_H
#include "net.h"

#define DIAG_SECONDS 300u
#define DIAG_CAPACITY 128u
#define DIAG_PAGE 5u
enum DiagMode { DIAG_IDLE, DIAG_RUNNING, DIAG_STOPPED, DIAG_ARMED };
enum DiagResult { DIAG_ANSWER, DIAG_DENIED, DIAG_TIMEOUT, DIAG_EMPTY_ANSWER, DIAG_TRUNCATED, DIAG_LOCAL_ERROR, DIAG_DNS_RCODE, DIAG_REDIRECT, DIAG_SUPPRESSED };
enum DiagAction { DIAG_NONE, DIAG_START, DIAG_STOP, DIAG_CLEAR };

typedef struct {
    char domain[NAME],source[NAME],title[TITLE],destination[IP_TEXT];
    uint32_t type,reason,result,rcode,hits,second,last;
} DiagRow;
typedef struct {
    uint32_t mode,elapsed,total,blocked,errors,psn,omitted;
    uint32_t issues,index,matches,shown,confirm;
    char target[TITLE];
    DiagRow rows[DIAG_PAGE];
} DiagPage;

// Result storage belongs to the service, independent of dashboard sessions.
// The ticket excludes requests already in flight when a capture starts.
bool diag_watches(int64_t now);
uint32_t diag_ticket(const char *foreground,int64_t now);
void diag_record(uint32_t ticket,const DiagRow *row,int64_t now);
void diag_page(DiagPage *page,enum DiagAction action,int64_t now);
#endif
