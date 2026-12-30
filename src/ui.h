#ifndef NETBLOCKER_UI_H
#define NETBLOCKER_UI_H
#include "net.h"
#include "display.h"
#include "updates.h"
#include "view.h"
typedef struct {
    Config cfg;
    ToolPanel tools;
    AppPage apps;
    RoutePanel routing;
    DiagPage diag;
    enum DiagAction diag_action;
    int route_origin;
    bool catalog_request,catalog_reload;
    UpdateState updates;
    int update_row;
    char offered[20];
    bool offer_from_panel;
    enum UpdateAction request;
    Profile draft;
    int edit_row;
    bool private_import;
    Status live;
    bool damaged, exit, upper;
    bool retry_dns, continue_dns;
    unsigned tool_request; // ToolRow plus one, owned by dashboard.c
    int tab,row,col,dialog,action,key,file,nfiles;
    char files[FILES][256];
    char input[SOURCE],message[256];
    Event inspected;
    unsigned message_until;
    unsigned now;
    int pending_idx;
    bool pending_remote,ready;
    char pending_source[SOURCE],pending_path[512];
} UI;
bool manual_active(const UI *);
bool offer_update(UI *);
void step(UI *,int);
void type_char(UI *,char);
void notify(UI *,const char *);
bool refresh_activity(UI *,const Status *);
void finish_import(UI *,char *,const char *);
char *fetch_list_interruptible(const char *,bool,char *,size_t,bool (*)(void));
char *fetch_list(const char *,bool,char *,size_t);
#endif
