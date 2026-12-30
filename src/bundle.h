#ifndef NB_BUNDLE_H
#define NB_BUNDLE_H
#include "net.h"

typedef struct {
    const char *path;
    size_t offset, packed, size;
    unsigned char sha256[32];
} Asset;

extern const Asset nb_assets[];
extern const size_t nb_count, nb_roots_size, nb_app_size;
extern const unsigned char nb_app[], nb_roots[], nb_key[32], nb_receipt[128];
extern const char nb_repo[], nb_title[], nb_media_info[];
extern const char nb_store_digest[];
bool store_dashboard(void);
bool managed_dashboard(void);
bool install_app(void);
void install_status(const char *state);
#endif
