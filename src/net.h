#ifndef NETBLOCKER_H
#define NETBLOCKER_H
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <time.h>

#ifdef PS5
#define ROOT "/data/netBlocker"
#define DNS_PORT 53
#else
#define ROOT "./netBlocker-data"
#define DNS_PORT 1053
#endif
#define STATE ROOT "/policy.txt"
#define INBOX ROOT "/import"
#define CACHE ROOT "/cache"
#define NAME 254
#define SOURCE 512
#define MAX_PERSONAL 256
#define MAX_LISTS 24
#define MAX_DOMAINS 300000
#define MAX_BYTES (12u*1024u*1024u)
#define RECENT 96
#define TIMERS 16
#define MAX_PROFILES 32
#define LABEL 41
#define TITLE 16
#define SESSION_SECONDS 1800u

enum Mode { FILTER, LOCK, OPEN };
enum Reason { PASS, EXCEPTION, PERSONAL, IMPORTED, UPDATES, METRICS, NETWORK, LOCKED, SESSION_BLOCK, FAILED, ROUTED };
enum SessionMode { STANDARD, DENY_LIST, ONLY_LIST, DENY_DNS };
typedef struct {
    char name[LABEL], title[TITLE];
    unsigned mode;
    uint32_t mask;
} Profile;
enum Preset { UPDATE=1, TELEMETRY=2, PSN=4 };
typedef struct { char domain[NAME]; bool allow; } Rule;
#define MAX_ROUTES 48u
#define IP_TEXT 46
#define TRIAL_SECONDS 300u
#define ROUTE_IN INBOX "/routes.nbr"
#define ROUTE_OUT ROOT "/routes-export.nbr"
typedef struct {
    char domain[NAME],v4[16],v6[IP_TEXT],title[TITLE],name[LABEL];
    uint32_t enabled,children;
} Route;
typedef struct {
    uint32_t count,paused;
    char custom[IP_TEXT];
    Route items[MAX_ROUTES];
} Routing;
typedef struct { char source[SOURCE]; unsigned id, count; bool enabled, remote; } List;
typedef struct {
    unsigned revision, mode, presets, resolver, nr, nl;
    Routing routes;
    Rule rules[MAX_PERSONAL];
    List lists[MAX_LISTS];
    unsigned np, manual, expires;
    unsigned refresh, quiet; // Off, 6h, daily, weekly. Quiet disables profile notices.
    Profile profiles[MAX_PROFILES];
} Config;
typedef struct { Config cfg; char **domains; size_t n, offset[MAX_LISTS], global_count; } Policy;
typedef struct { char domain[NAME]; uint32_t when; uint16_t type, reason; char game[TITLE]; uint32_t hits, temporary; } Event;
typedef struct {
    uint32_t seconds, queries, denied, routed;
} GameTotals;
typedef struct {
    uint32_t revision, errors, mode, active, count, blocked, failed, used;
    uint32_t session, manual, detector;
    // 0 means the daemon holds the socket. Otherwise preserve the OS error.
    int dns4_error, dns6_error;
    char foreground[TITLE], label[LABEL];
    GameTotals games[MAX_PROFILES]; // indexed by profile at this revision
    Event events[RECENT];
} Status;
extern const char *resolvers[3];
bool valid_title(const char *);
bool profiles_valid(const Config *);
unsigned session_for(const Config *,const char *,time_t);
int explain_decision(const Policy *,const char *,unsigned,char source[NAME]);
int session_decide(const Policy *,const char *,unsigned);
bool list_in_use(const Config *,unsigned);
void drop_list(Config *,unsigned);
void drop_profile(Config *,unsigned);
void focus_tick(Status *,int64_t,bool);
void focus_stop(void);
bool init_root(void);
bool init_dirs(void);
void defaults(Config *);
bool normalize(char *);
bool read_config(Config *,const char *);
bool save_config(Config *);
bool write_manifest(FILE *,const Config *,unsigned);
bool read_manifest(Config *,FILE *);
bool timed_set(const char *,unsigned,int64_t);
unsigned timed_left(const char *,int64_t);
void timed_clear(void);
Policy *compile_policy(const Config *);
void release_policy(Policy *);
int decide(const Policy *,const char *);
bool import_list(Config *,const char *source, bool remote, char *bytes, int index, unsigned *skipped);
bool is_remote(const char *);
void cache_path(char *, unsigned);
void prune_cache(const Config *,const Config *);
#endif
