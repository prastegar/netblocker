#ifndef NETBLOCKER_PROTOCOL_H
#define NETBLOCKER_PROTOCOL_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* One request in flight. HELLO has id 0, requests start at 1.
 * Header: magic NBIP, version, kind, payload length, request ID (big endian). */
#define NB_IPC_VERSION 1u
#define NB_IPC_HEADER_SIZE 16u
#define NB_IPC_MAX_PAYLOAD (1024u * 1024u)
enum nb_ipc_kind { NB_IPC_HELLO=1, NB_IPC_HELLO_ACK, NB_IPC_STATE_REQUEST,
                   NB_IPC_STATE, NB_IPC_COMMAND, NB_IPC_UNCHANGED, NB_IPC_CLOSE, NB_IPC_ERROR };
typedef struct { uint16_t kind; uint32_t length, request_id; } nb_ipc_header;
typedef struct { uint8_t *data; size_t size, pos; } nb_ipc_writer;
typedef struct { const uint8_t *data; size_t size, pos; } nb_ipc_reader;
bool nb_ipc_header_write(uint8_t *out, size_t size, const nb_ipc_header *h);
bool nb_ipc_header_read(const uint8_t *in, size_t size, nb_ipc_header *h);
bool nb_ipc_put_u32(nb_ipc_writer *w, uint32_t value);
bool nb_ipc_get_u32(nb_ipc_reader *r, uint32_t *value);
/* Length-prefixed text, excluding NUL; embedded NUL is rejected. */
bool nb_ipc_put_text(nb_ipc_writer *w, const char *text, size_t length);
bool nb_ipc_get_text(nb_ipc_reader *r, char *out, size_t capacity);
#endif
