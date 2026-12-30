#ifndef NB_VIEW_H
#define NB_VIEW_H
#include "net.h"
#include "updates.h"
#include "display.h"
#include <string.h>
#include "diagnostics.h"
#define NB_STATE_SCHEMA 7u
#define FILES 128
enum ToolRow { CHECK_DNS, REFRESH_LISTS, PROFILE_ALERTS, CLEAR_TIMERS, BACKUP_SETTINGS, RESTORE_SETTINGS, TOOL_COUNT };
typedef struct {
    unsigned cursor, duration, remaining, timers, suggestions;
    char search[NAME], health[128], filtering[128], schedule[128];
} ToolPanel;
enum Screen { HOME, RULES, LISTS, LOG, PROFILES, TAB_COUNT };
enum Dialog { NORMAL, CONFIRM_MODE, TYPING, PICK, REMOVE, EXIT_APP, WORKING, INSPECT, EDIT_PROFILE, START_PROFILE, UPDATE_PANEL, UPDATE_OFFER, CONFIRM_NEW, CONFIRM_OLD, DNS_RECOVERY, TOOLS, TOOL_CONFIRM, TOOL_WORK, DIAGNOSTICS,
    ROUTE_LIST, ROUTE_EDIT, ROUTE_REVIEW, LOOKUP_MENU, APP_PICKER };
#define TILE_COLS 5u
#define TILE_COUNT 10u
#define TILE_EDGE 128u
#define TILE_BYTES (TILE_EDGE*TILE_EDGE*3u)
#define APP_LIMIT 2048u
enum PickUse { NEW_PROFILE, CHANGE_TITLE, ROUTE_APP, DIAG_APP };
typedef struct {
    char id[TITLE],name[96];
    uint32_t icon;
    unsigned char rgb[TILE_BYTES];
} AppTile;
typedef struct {
    uint32_t purpose,total,first,shown,cursor,loading,flags;
    AppTile tiles[TILE_COUNT];
} AppPage;
enum CatalogFlags { FROM_API=1, FROM_DISK=2, CAPPED=4, CATALOG_FAILED=8 };
enum RouteCommand { SAVE_ROUTE, TEST_ROUTE, DELETE_ROUTE, PAUSE_ROUTES, IMPORT_ROUTES, EXPORT_ROUTES, CUSTOM_DNS };
enum RouteField { HOST_FIELD, IPV4_FIELD, IPV6_FIELD, TITLE_FIELD, LABEL_FIELD, SUB_FIELD, ENABLE_FIELD, SAVE_FIELD };
enum RouteItem { NEW_ROUTE, MASTER_SWITCH, UPSTREAM_DNS, LOAD_ROUTES, WRITE_ROUTES, TRIAL_ITEM, FIRST_ROUTE };
typedef struct {
    Route draft,trial;
    uint32_t cursor,slot,field,command,remaining,choice;
    char info[160],resolver[IP_TEXT];
} RoutePanel;
enum Action { ADD_BLOCK, ADD_ALLOW, ADD_URL, SET_LABEL, SET_TITLE, SEARCH_LOG, ROUTE_HOST, ROUTE_IPV4, ROUTE_IPV6, ROUTE_TITLE, ROUTE_NAME, DNS_ADDRESS };
static inline const char *game_label(const Config *c,const char *id) {
    if(*id) for(unsigned i=0;i<c->np;i++)
        if(!strcmp(c->profiles[i].title,id)) return c->profiles[i].name;
    return id;
}
static inline bool dns_limited(const Status *s) {
    return s->dns4_error || s->dns6_error;
}
#define NB_RESOLVERS "1.1.1.1","9.9.9.9","8.8.8.8"
#define NB_KEYBOARD "1234567890","qwertyuiop","asdfghjkl-","zxcvbnm._/","?:=&%+~@,!"
static inline bool timer_active(const Config *c) {
    time_t now=time(NULL);
    return c->manual && c->expires>now && c->expires-now<=SESSION_SECONDS;
}
#endif
