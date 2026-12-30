#ifndef NB_STATE_DECODE_H
#define NB_STATE_DECODE_H
#include "view.h"
#include "protocol.h"
/* Presentation snapshot; no execution commands or import paths. */
typedef struct {
    Config cfg;
    ToolPanel tools;
    AppPage apps;
    RoutePanel routing;
    DiagPage diag;
    UpdateState updates;
    int update_row;
    Profile draft;
    int edit_row;
    bool private_import;
    Status live;
    bool damaged, upper;
    bool continue_dns;
    int tab,row,col,dialog,action,key,file,nfiles;
    char files[FILES][256];
    char input[SOURCE],message[256];
    Event inspected;
    unsigned message_until;
    unsigned now;
} nb_view_state;
/* Decode into an unpublished buffer. Discard its contents on failure. */
bool nb_state_unpack(nb_ipc_reader *reader, nb_view_state *out);
/* Decode exactly one payload. On failure, output and reader remain unchanged. */
bool nb_state_decode(nb_ipc_reader *reader, nb_view_state *out);
#endif
