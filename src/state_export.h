#ifndef NB_STATE_EXPORT_H
#define NB_STATE_EXPORT_H
#include "ui.h"
#include "protocol.h"
/* Dashboard snapshot. Call on the dashboard owner thread only.
 * No backend-only commands, pointers or pending import paths are serialized.
 * On failure the writer position is unchanged; buffer contents are unspecified. */
bool nb_state_export(nb_ipc_writer *writer, const UI *ui);
#endif
