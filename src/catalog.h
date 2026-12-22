#ifndef NB_CATALOG_H
#define NB_CATALOG_H
#include "ui.h"
bool catalog_tick(UI *u);
void catalog_stop(void);
bool catalog_png(const unsigned char *src,size_t len,unsigned char rgb[TILE_BYTES]);
#endif
