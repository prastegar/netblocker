#ifndef NB_RENDER_H
#define NB_RENDER_H
#include "state_decode.h"
/* The SDL thread owns the canvas, vector glyph cache and static background.
   A NULL view draws the disconnected screen. RGB888 pixels have no alpha. */
bool render_size(int width,int height);
const uint32_t *render_view(const nb_view_state *view,const char *connection);
const uint32_t *render_close_guide(void);
void render_free(void);
#endif
