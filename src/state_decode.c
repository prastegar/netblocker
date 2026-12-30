#include "state_decode.h"
#include <limits.h>
#include <stdlib.h>
#include <string.h>
static bool read_Profile(nb_ipc_reader *w, Profile *v) {
    if(!nb_ipc_get_text(w,v->name,sizeof v->name)) return false;
    if(!nb_ipc_get_text(w,v->title,sizeof v->title)) return false;
    { uint32_t n; if(!nb_ipc_get_u32(w,&n)) return false; v->mode=n; }
    { uint32_t n; if(!nb_ipc_get_u32(w,&n)) return false; v->mask=n; }
    return true;
}
static bool read_Rule(nb_ipc_reader *w, Rule *v) {
    if(!nb_ipc_get_text(w,v->domain,sizeof v->domain)) return false;
    { uint32_t n; if(!nb_ipc_get_u32(w,&n) || n>1) return false; v->allow=n; }
    return true;
}
static bool read_List(nb_ipc_reader *w, List *v) {
    if(!nb_ipc_get_text(w,v->source,sizeof v->source)) return false;
    { uint32_t n; if(!nb_ipc_get_u32(w,&n)) return false; v->id=n; }
    { uint32_t n; if(!nb_ipc_get_u32(w,&n)) return false; v->count=n; }
    { uint32_t n; if(!nb_ipc_get_u32(w,&n) || n>1) return false; v->enabled=n; }
    { uint32_t n; if(!nb_ipc_get_u32(w,&n) || n>1) return false; v->remote=n; }
    return true;
}
static bool read_Event(nb_ipc_reader *w, Event *v) {
    if(!nb_ipc_get_u32(w,&v->temporary) || v->temporary>1) return false;
    if(!nb_ipc_get_text(w,v->game,sizeof v->game) || !nb_ipc_get_u32(w,&v->hits) || v->hits>RECENT) return false;
    if(!nb_ipc_get_text(w,v->domain,sizeof v->domain)) return false;
    { uint32_t n; if(!nb_ipc_get_u32(w,&n)) return false; v->when=n; }
    { uint32_t n; if(!nb_ipc_get_u32(w,&n) || n>UINT16_MAX) return false; v->type=n; }
    { uint32_t n; if(!nb_ipc_get_u32(w,&n) || n>UINT16_MAX) return false; v->reason=n; }
    return true;
}
static bool read_Route(nb_ipc_reader *w, Route *p) {
    if(!nb_ipc_get_u32(w,&p->enabled)) return false;
    if(!nb_ipc_get_u32(w,&p->children)) return false;
    if(!nb_ipc_get_text(w,p->domain,sizeof p->domain)) return false;
    if(!nb_ipc_get_text(w,p->v4,sizeof p->v4)) return false;
    if(!nb_ipc_get_text(w,p->v6,sizeof p->v6)) return false;
    if(!nb_ipc_get_text(w,p->title,sizeof p->title)) return false;
    if(!nb_ipc_get_text(w,p->name,sizeof p->name)) return false;
    return p->enabled<=1 && p->children<=1;
}
static bool read_Routing(nb_ipc_reader *w, Routing *p) {
    if(!nb_ipc_get_u32(w,&p->count)) return false;
    if(!nb_ipc_get_u32(w,&p->paused)) return false;
    if(!nb_ipc_get_text(w,p->custom,sizeof p->custom)) return false;
    if(p->count>MAX_ROUTES || p->paused>1) return false;
    for(unsigned i=0;i<p->count;i++) if(!read_Route(w,p->items+i)) return false;
    return true;
}
static bool read_RoutePanel(nb_ipc_reader *w, RoutePanel *p) {
    if(!nb_ipc_get_u32(w,&p->cursor)) return false;
    if(!nb_ipc_get_u32(w,&p->slot)) return false;
    if(!nb_ipc_get_u32(w,&p->field)) return false;
    if(!nb_ipc_get_u32(w,&p->command)) return false;
    if(!nb_ipc_get_u32(w,&p->remaining)) return false;
    if(!nb_ipc_get_u32(w,&p->choice)) return false;
    if(!nb_ipc_get_text(w,p->info,sizeof p->info)) return false;
    if(!nb_ipc_get_text(w,p->resolver,sizeof p->resolver)) return false;
    return p->slot<=MAX_ROUTES && p->field<=SAVE_FIELD && p->command<=CUSTOM_DNS &&
        p->remaining<=TRIAL_SECONDS && p->choice<=4 && read_Route(w,&p->draft) && read_Route(w,&p->trial);
}
static bool read_Config(nb_ipc_reader *w, Config *v) {
    { uint32_t n; if(!nb_ipc_get_u32(w,&n)) return false; v->revision=n; }
    { uint32_t n; if(!nb_ipc_get_u32(w,&n)) return false; v->mode=n; }
    { uint32_t n; if(!nb_ipc_get_u32(w,&n)) return false; v->presets=n; }
    { uint32_t n; if(!nb_ipc_get_u32(w,&n)) return false; v->resolver=n; }
    { uint32_t n; if(!nb_ipc_get_u32(w,&n)) return false; v->nr=n; }
    { uint32_t n; if(!nb_ipc_get_u32(w,&n)) return false; v->nl=n; }
    { uint32_t n; if(!nb_ipc_get_u32(w,&n)) return false; v->np=n; }
    { uint32_t n; if(!nb_ipc_get_u32(w,&n)) return false; v->manual=n; }
    { uint32_t n; if(!nb_ipc_get_u32(w,&n)) return false; v->expires=n; }
    if((uint32_t)v->nr>MAX_PERSONAL) return false;
    for(unsigned i=0;i<(unsigned)v->nr;i++)
        if(!read_Rule(w,&v->rules[i])) return false;
    if((uint32_t)v->nl>MAX_LISTS) return false;
    for(unsigned i=0;i<(unsigned)v->nl;i++)
        if(!read_List(w,&v->lists[i])) return false;
    if((uint32_t)v->np>MAX_PROFILES) return false;
    for(unsigned i=0;i<(unsigned)v->np;i++)
        if(!read_Profile(w,&v->profiles[i])) return false;
    return read_Routing(w,&v->routes);
}
static bool read_Status(nb_ipc_reader *w, Status *v) {
    { uint32_t n; if(!nb_ipc_get_u32(w,&n)) return false; v->revision=n; }
    { uint32_t n; if(!nb_ipc_get_u32(w,&n)) return false; v->errors=n; }
    { uint32_t n; if(!nb_ipc_get_u32(w,&n)) return false; v->mode=n; }
    { uint32_t n; if(!nb_ipc_get_u32(w,&n)) return false; v->active=n; }
    { uint32_t n; if(!nb_ipc_get_u32(w,&n)) return false; v->count=n; }
    { uint32_t n; if(!nb_ipc_get_u32(w,&n)) return false; v->blocked=n; }
    { uint32_t n; if(!nb_ipc_get_u32(w,&n)) return false; v->failed=n; }
    { uint32_t n; if(!nb_ipc_get_u32(w,&n)) return false; v->used=n; }
    { uint32_t n; if(!nb_ipc_get_u32(w,&n)) return false; v->session=n; }
    { uint32_t n; if(!nb_ipc_get_u32(w,&n)) return false; v->manual=n; }
    { uint32_t n; if(!nb_ipc_get_u32(w,&n)) return false; v->detector=n; }
    { uint32_t n; if(!nb_ipc_get_u32(w,&n) || n>INT_MAX) return false; v->dns4_error=n; }
    { uint32_t n; if(!nb_ipc_get_u32(w,&n) || n>INT_MAX) return false; v->dns6_error=n; }
    if(!nb_ipc_get_text(w,v->foreground,sizeof v->foreground)) return false;
    if(!nb_ipc_get_text(w,v->label,sizeof v->label)) return false;
    for(unsigned i=0;i<MAX_PROFILES;i++) {
        if(!nb_ipc_get_u32(w,&v->games[i].seconds)) return false;
        if(!nb_ipc_get_u32(w,&v->games[i].queries)) return false;
        if(!nb_ipc_get_u32(w,&v->games[i].denied)) return false;
        if(!nb_ipc_get_u32(w,&v->games[i].routed)) return false;
        const GameTotals *g=&v->games[i];
        if(g->denied>g->queries || g->routed>g->queries-g->denied) return false;
    }
    if((uint32_t)v->used>RECENT) return false;
    for(unsigned i=0;i<(unsigned)v->used;i++)
        if(!read_Event(w,&v->events[i])) return false;
    return true;
}
static bool read_UpdateState(nb_ipc_reader *w, UpdateState *v) {
    { uint32_t n; if(!nb_ipc_get_u32(w,&n) || n>1) return false; v->enabled=n; }
    { uint32_t n; if(!nb_ipc_get_u32(w,&n) || n>1) return false; v->automatic=n; }
    { uint32_t n; if(!nb_ipc_get_u32(w,&n) || n>1) return false; v->managed=n; }
    { uint32_t n; if(!nb_ipc_get_u32(w,&n) || n>1) return false; v->available=n; }
    { uint32_t n; if(!nb_ipc_get_u32(w,&n) || n>1) return false; v->backup=n; }
    { uint32_t n; if(!nb_ipc_get_u32(w,&n) || n>1) return false; v->pending=n; }
    { uint32_t n; if(!nb_ipc_get_u32(w,&n) || n>1) return false; v->busy=n; }
    if(!nb_ipc_get_text(w,v->latest,sizeof v->latest)) return false;
    if(!nb_ipc_get_text(w,v->previous,sizeof v->previous)) return false;
    if(!nb_ipc_get_text(w,v->status,sizeof v->status)) return false;
    return true;
}
static bool read_apps(nb_ipc_reader *w, AppPage *p) {
    if(!nb_ipc_get_u32(w,&p->purpose)) return false;
    if(!nb_ipc_get_u32(w,&p->total)) return false;
    if(!nb_ipc_get_u32(w,&p->first)) return false;
    if(!nb_ipc_get_u32(w,&p->shown)) return false;
    if(!nb_ipc_get_u32(w,&p->cursor)) return false;
    if(!nb_ipc_get_u32(w,&p->loading)) return false;
    if(!nb_ipc_get_u32(w,&p->flags)) return false;
    if(p->purpose>DIAG_APP || p->total>APP_LIMIT || p->first>p->total || p->first%TILE_COUNT ||
       p->shown>TILE_COUNT || p->shown>p->total-p->first || p->flags>15 || p->loading>1 ||
       (p->shown?p->cursor>=p->shown:p->cursor!=0)) return false;
    for(unsigned i=0;i<TILE_COUNT && i<p->shown;i++) {
        AppTile *t=p->tiles+i;
        if(!nb_ipc_get_u32(w,&t->icon)) return false;
        if(!nb_ipc_get_text(w,t->id,sizeof t->id)) return false;
        if(!nb_ipc_get_text(w,t->name,sizeof t->name)) return false;
        if(t->icon>1 || strlen(t->id)!=9 || !*t->name) return false;
        if(t->icon) {
            if(w->pos>w->size || TILE_BYTES>w->size-w->pos) return false;
            memcpy(t->rgb,w->data+w->pos,TILE_BYTES);
            w->pos+=TILE_BYTES;
        }
    }
    return true;
}
static bool read_diag(nb_ipc_reader *w, DiagPage *p) {
    if(!nb_ipc_get_u32(w,&p->mode)) return false;
    if(!nb_ipc_get_u32(w,&p->elapsed)) return false;
    if(!nb_ipc_get_u32(w,&p->total)) return false;
    if(!nb_ipc_get_u32(w,&p->blocked)) return false;
    if(!nb_ipc_get_u32(w,&p->errors)) return false;
    if(!nb_ipc_get_u32(w,&p->psn)) return false;
    if(!nb_ipc_get_u32(w,&p->omitted)) return false;
    if(!nb_ipc_get_u32(w,&p->issues)) return false;
    if(!nb_ipc_get_u32(w,&p->index)) return false;
    if(!nb_ipc_get_u32(w,&p->matches)) return false;
    if(!nb_ipc_get_u32(w,&p->shown)) return false;
    if(!nb_ipc_get_u32(w,&p->confirm)) return false;
    if(!nb_ipc_get_text(w,p->target,sizeof p->target)) return false;
    if(p->shown>DIAG_PAGE) return false;
    if(p->mode>DIAG_ARMED || (p->mode==DIAG_ARMED && (!*p->target || p->total)) || p->elapsed>DIAG_SECONDS || p->blocked>p->total ||
       p->errors>p->total-p->blocked || p->psn>p->blocked || p->omitted>p->total ||
       p->matches>DIAG_CAPACITY || p->matches>p->total || p->issues>1 || p->confirm>1 ||
       (p->confirm && p->mode!=DIAG_STOPPED) || (p->mode==DIAG_IDLE && p->total) ||
       (p->matches?p->index>=p->matches:p->index!=0)) return false;
    unsigned left=p->matches-p->index/DIAG_PAGE*DIAG_PAGE;
    if(p->shown!=(left<DIAG_PAGE?left:DIAG_PAGE)) return false;
    for(unsigned i=0;i<DIAG_PAGE && i<p->shown;i++) {
        DiagRow *r=&p->rows[i];
        if(!nb_ipc_get_u32(w,&r->type)) return false;
        if(!nb_ipc_get_u32(w,&r->reason)) return false;
        if(!nb_ipc_get_u32(w,&r->result)) return false;
        if(!nb_ipc_get_u32(w,&r->rcode)) return false;
        if(!nb_ipc_get_u32(w,&r->hits)) return false;
        if(!nb_ipc_get_u32(w,&r->second)) return false;
        if(!nb_ipc_get_u32(w,&r->last)) return false;
        if(!nb_ipc_get_text(w,r->destination,sizeof r->destination)) return false;
        if(!nb_ipc_get_text(w,r->domain,sizeof r->domain)) return false;
        if(!nb_ipc_get_text(w,r->source,sizeof r->source)) return false;
        if(!nb_ipc_get_text(w,r->title,sizeof r->title)) return false;
        if(!r->domain[0] || r->type>65535 || r->reason>ROUTED || r->result>DIAG_SUPPRESSED ||
           r->rcode>15 || !r->hits || r->hits>p->total || r->second>p->elapsed || r->last>p->elapsed ||
           (r->reason==ROUTED)!=(r->result==DIAG_REDIRECT || r->result==DIAG_SUPPRESSED) ||
           (p->issues && (r->result==DIAG_ANSWER || r->result==DIAG_REDIRECT)) || (*p->target && strcmp(r->title,p->target)) ||
           (r->result==DIAG_DENIED)!=(r->reason>=PERSONAL && r->reason<FAILED)) return false;
    }
    return true;
}
static bool read_view(nb_ipc_reader *w, nb_view_state *v) {
    if(!read_Config(w,&v->cfg)) return false;
    if(!nb_ipc_get_u32(w,&v->cfg.refresh)) return false;
    if(!nb_ipc_get_u32(w,&v->cfg.quiet)) return false;
    if(!nb_ipc_get_u32(w,&v->tools.cursor)) return false;
    if(!nb_ipc_get_u32(w,&v->tools.duration)) return false;
    if(!nb_ipc_get_u32(w,&v->tools.remaining)) return false;
    if(!nb_ipc_get_u32(w,&v->tools.timers)) return false;
    if(!nb_ipc_get_u32(w,&v->tools.suggestions)) return false;
    if(!nb_ipc_get_text(w,v->tools.search,sizeof v->tools.search)) return false;
    if(!nb_ipc_get_text(w,v->tools.health,sizeof v->tools.health)) return false;
    if(!nb_ipc_get_text(w,v->tools.filtering,sizeof v->tools.filtering)) return false;
    if(!nb_ipc_get_text(w,v->tools.schedule,sizeof v->tools.schedule)) return false;
    if(!read_UpdateState(w,&v->updates)) return false;
    if(!read_Profile(w,&v->draft)) return false;
    if(!read_Status(w,&v->live)) return false;
    if(!read_Event(w,&v->inspected)) return false;
    { uint32_t n; if(!nb_ipc_get_u32(w,&n) || n>INT_MAX) return false; v->update_row=n; }
    { uint32_t n; if(!nb_ipc_get_u32(w,&n) || n>INT_MAX) return false; v->edit_row=n; }
    { uint32_t n; if(!nb_ipc_get_u32(w,&n) || n>1) return false; v->private_import=n; }
    { uint32_t n; if(!nb_ipc_get_u32(w,&n) || n>1) return false; v->damaged=n; }
    { uint32_t n; if(!nb_ipc_get_u32(w,&n) || n>1) return false; v->upper=n; }
    { uint32_t n; if(!nb_ipc_get_u32(w,&n) || n>1) return false; v->continue_dns=n; }
    { uint32_t n; if(!nb_ipc_get_u32(w,&n) || n>INT_MAX) return false; v->tab=n; }
    { uint32_t n; if(!nb_ipc_get_u32(w,&n) || n>INT_MAX) return false; v->row=n; }
    { uint32_t n; if(!nb_ipc_get_u32(w,&n) || n>INT_MAX) return false; v->col=n; }
    { uint32_t n; if(!nb_ipc_get_u32(w,&n) || n>INT_MAX) return false; v->dialog=n; }
    { uint32_t n; if(!nb_ipc_get_u32(w,&n) || n>INT_MAX) return false; v->action=n; }
    { uint32_t n; if(!nb_ipc_get_u32(w,&n) || n>INT_MAX) return false; v->key=n; }
    { uint32_t n; if(!nb_ipc_get_u32(w,&n) || n>INT_MAX) return false; v->file=n; }
    { uint32_t n; if(!nb_ipc_get_u32(w,&n) || n>INT_MAX) return false; v->nfiles=n; }
    { uint32_t n; if(!nb_ipc_get_u32(w,&n)) return false; v->message_until=n; }
    { uint32_t n; if(!nb_ipc_get_u32(w,&n)) return false; v->now=n; }
    if(!nb_ipc_get_text(w,v->input,sizeof v->input)) return false;
    if(!nb_ipc_get_text(w,v->message,sizeof v->message)) return false;
    if((uint32_t)v->nfiles>FILES) return false;
    for(unsigned i=0;i<(unsigned)v->nfiles;i++)
        if(!nb_ipc_get_text(w,v->files[i],sizeof v->files[i])) return false;
    if(v->dialog==APP_PICKER) return read_apps(w,&v->apps);
    if(v->dialog>=ROUTE_LIST && !read_RoutePanel(w,&v->routing)) return false;
    if(v->dialog==DIAGNOSTICS || v->dialog==LOOKUP_MENU)
        return (v->tab==LOG || v->tab==PROFILES) && read_diag(w,&v->diag);
    return true;
}
static bool valid(const nb_view_state *v) {
    if(v->cfg.refresh>3 || v->cfg.quiet>1 || v->tools.cursor>=TOOL_COUNT ||
       v->tools.duration>3 || v->tools.remaining>1800 || v->tools.timers>TIMERS ||
       v->tools.suggestions>1) return false;
    if(v->cfg.mode>OPEN || v->live.mode>OPEN || v->cfg.resolver>=3 ||
       v->cfg.presets>7 || v->cfg.manual>v->cfg.np || v->live.detector>2 ||
       v->live.manual>1 || v->live.session>MAX_PROFILES ||
       v->draft.mode>DENY_DNS || v->tab>=TAB_COUNT || v->dialog>APP_PICKER ||
       v->action>DNS_ADDRESS || v->key>51 || v->col>2 || v->update_row>3 ||
       v->edit_row>MAX_LISTS+3 || v->file>=FILES || v->inspected.reason>ROUTED)
        return false;
    for(unsigned i=0;i<v->cfg.np;i++) 
        if(v->cfg.profiles[i].mode>DENY_DNS || (v->cfg.profiles[i].mask>>v->cfg.nl)) return false;
    for(unsigned i=0;i<v->live.used;i++) if(v->live.events[i].reason>ROUTED) return false;
    if(v->dialog>=ROUTE_LIST && v->dialog<=LOOKUP_MENU && (v->routing.cursor>=FIRST_ROUTE+v->cfg.routes.count ||
       (v->routing.slot!=MAX_ROUTES && v->routing.slot>=v->cfg.routes.count))) return false;
    if(v->dialog==TOOL_CONFIRM && v->tools.cursor<CLEAR_TIMERS) return false;
    if(v->dialog==TOOL_WORK && v->tools.cursor<BACKUP_SETTINGS) return false;
    if(v->dialog==UPDATE_OFFER && (v->update_row>1 || !v->updates.enabled ||
       !v->updates.available || !*v->updates.latest || v->updates.automatic ||
       v->updates.busy || v->updates.pending)) return false;
    if(v->dialog==LOOKUP_MENU && !v->diag.shown) return false;
    unsigned maxrow=0;
    switch(v->tab) {
    case HOME: maxrow=4; break;
    case RULES: maxrow=v->cfg.nr; break;
    case LISTS: maxrow=v->cfg.nl; break;
    case PROFILES: maxrow=v->cfg.np; break;
    case LOG: maxrow=v->live.used?v->live.used-1:0; break;
    }
    if((unsigned)v->row>maxrow) return false;
    if(v->dialog==REMOVE && (!v->row || (v->tab!=RULES && v->tab!=LISTS && v->tab!=PROFILES))) return false;
    if(v->dialog==PICK && v->nfiles && v->file>=v->nfiles) return false;
    return true;
}
bool nb_state_unpack(nb_ipc_reader *reader, nb_view_state *out) {
    if(!reader || !out || reader->pos>reader->size || reader->size-reader->pos>NB_IPC_MAX_PAYLOAD) return false;
    nb_ipc_reader tmp=*reader;
    uint32_t schema;
    if(!nb_ipc_get_u32(&tmp,&schema) || schema!=NB_STATE_SCHEMA) return false;
    memset(out,0,sizeof *out);
    if(!read_view(&tmp,out) || tmp.pos!=tmp.size || !valid(out)) return false;
    *reader=tmp;
    return true;
}
bool nb_state_decode(nb_ipc_reader *reader, nb_view_state *out) {
    if(!out) return false;
    nb_view_state *v=malloc(sizeof *v);
    if(!v) return false;
    bool ok=nb_state_unpack(reader,v);
    if(ok) *out=*v;
    free(v);
    return ok;
}
