#ifndef NB_HEALTH_PROBE_H
#define NB_HEALTH_PROBE_H
#include <stdbool.h>
#include <stdint.h>
#include <sys/types.h>
#include <sys/socket.h>

enum { HEALTH_TIMEOUT_MS=1400 };
// A single maintenance worker owns begin/finish. Only the local DNS listener
// may consume a probe. No policy or forwarding decision depends on this flag.
bool health_probe_begin(int fd,const unsigned char *query,size_t len,int64_t now);
bool health_probe_match(const struct sockaddr_storage *client,socklen_t size,
                        const unsigned char *query,size_t len,int64_t now);
bool health_probe_finish(void);
void health_probe_reset(int family);
#endif
