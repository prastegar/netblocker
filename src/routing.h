#ifndef NB_ROUTING_H
#define NB_ROUTING_H
#include "net.h"
bool route_ip(const char *,int);
bool route_protected(const char *);
const char *route_problem(const Route *);
bool routing_valid(const Routing *);
bool route_same(const Route *,const Route *);
bool route_overlap(const Route *,const Route *);
bool route_parse(Routing *,char *,char **);
void routes_write(FILE *,const Routing *);
bool routes_export(const Routing *);
bool routes_import(Routing *);
int64_t route_clock(void);
unsigned trial_read(Route *,int64_t);
bool trial_start(const Route *,int64_t);
void trial_stop(void);
bool routing_watches(const Routing *);
bool route_select(const Config *,const char *,const char *,unsigned,int64_t,Route *);
size_t route_reply(const Route *,unsigned,unsigned char *,size_t,size_t);
const char *resolver_ip(const Config *);
int resolver_socket(const Config *);
bool first_address(const unsigned char *,size_t,size_t,unsigned,char [IP_TEXT]);
void compare_dns(const Config *,const char *,const char *,unsigned,char [160]);
#endif
