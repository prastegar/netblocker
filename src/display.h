#ifndef NETBLOCKER_DISPLAY_H
#define NETBLOCKER_DISPLAY_H
#include "protocol.h"
#include <stddef.h>
#include <stdint.h>
#define NB_DISPLAY_PORT 19780
enum Key { NONE, UP, DOWN, LEFT, RIGHT, ACCEPT, BACK, SQUARE, TRIANGLE, PREV, NEXT, OPTIONS };

/* Each socket owner keeps its own timeout and optional cancellation hook.
   Initialize fd to -1 before connecting, or to an accepted descriptor. */
typedef struct {
    int fd;
    int timeout_ms;
    const char *stage;
    bool rejected; /* Only a validated rejection or a local token mismatch. */
    bool (*cancelled)(void);
} nb_transport;

bool nb_send(nb_transport *io,const void *data,size_t size);
bool nb_recv(nb_transport *io,void *data,size_t size);
bool nb_timeouts(nb_transport *io,int seconds);
bool nb_pair(nb_transport *io,bool server);
bool nb_connect(nb_transport *io);
bool nb_message(nb_transport *io,uint16_t kind,uint32_t id,const void *payload,size_t size);
bool nb_header(nb_transport *io,nb_ipc_header *h);
/* A state request has no payload. Commands carry exactly one nonzero key. */
bool nb_input(nb_transport *io,uint32_t id,unsigned char *key);
bool nb_request(nb_transport *io,uint32_t id,unsigned char key,void *payload,size_t capacity,
                nb_ipc_header *reply);
#endif
