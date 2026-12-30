#include "state_export.h"
#include <string.h>
static bool text(nb_ipc_writer *w, const char *s, size_t cap) {
    const char *end=memchr(s,0,cap);
    return end && nb_ipc_put_text(w,s,(size_t)(end-s));
}
static bool write_Profile(nb_ipc_writer *w, const Profile *v) {
    if(!text(w,v->name,sizeof v->name)) return false;
    if(!text(w,v->title,sizeof v->title)) return false;
    if(!nb_ipc_put_u32(w,(uint32_t)v->mode)) return false;
    if(!nb_ipc_put_u32(w,(uint32_t)v->mask)) return false;
    return true;
}
static bool write_Rule(nb_ipc_writer *w, const Rule *v) {
    if(!text(w,v->domain,sizeof v->domain)) return false;
    if(!nb_ipc_put_u32(w,(uint32_t)v->allow)) return false;
    return true;
}
static bool write_List(nb_ipc_writer *w, const List *v) {
    if(!text(w,v->source,sizeof v->source)) return false;
    if(!nb_ipc_put_u32(w,(uint32_t)v->id)) return false;
    if(!nb_ipc_put_u32(w,(uint32_t)v->count)) return false;
    if(!nb_ipc_put_u32(w,(uint32_t)v->enabled)) return false;
    if(!nb_ipc_put_u32(w,(uint32_t)v->remote)) return false;
    return true;
}
static bool write_Event(nb_ipc_writer *w, const Event *v) {
    if(!nb_ipc_put_u32(w,v->temporary)) return false;
    if(!text(w,v->game,sizeof v->game) || !nb_ipc_put_u32(w,v->hits)) return false;
    if(!text(w,v->domain,sizeof v->domain)) return false;
    if(!nb_ipc_put_u32(w,(uint32_t)v->when)) return false;
    if(!nb_ipc_put_u32(w,(uint32_t)v->type)) return false;
    if(!nb_ipc_put_u32(w,(uint32_t)v->reason)) return false;
    return true;
}
static bool write_Route(nb_ipc_writer *w, const Route *p) {
    if(!nb_ipc_put_u32(w,p->enabled)) return false;
    if(!nb_ipc_put_u32(w,p->children)) return false;
    if(!text(w,p->domain,sizeof p->domain)) return false;
    if(!text(w,p->v4,sizeof p->v4)) return false;
    if(!text(w,p->v6,sizeof p->v6)) return false;
    if(!text(w,p->title,sizeof p->title)) return false;
    if(!text(w,p->name,sizeof p->name)) return false;
    return p->enabled<=1 && p->children<=1;
}
static bool write_Routing(nb_ipc_writer *w, const Routing *p) {
    if(!nb_ipc_put_u32(w,p->count)) return false;
    if(!nb_ipc_put_u32(w,p->paused)) return false;
    if(!text(w,p->custom,sizeof p->custom)) return false;
    if(p->count>MAX_ROUTES || p->paused>1) return false;
    for(unsigned i=0;i<p->count;i++) if(!write_Route(w,p->items+i)) return false;
    return true;
}
static bool write_RoutePanel(nb_ipc_writer *w, const RoutePanel *p) {
    if(!nb_ipc_put_u32(w,p->cursor)) return false;
    if(!nb_ipc_put_u32(w,p->slot)) return false;
    if(!nb_ipc_put_u32(w,p->field)) return false;
    if(!nb_ipc_put_u32(w,p->command)) return false;
    if(!nb_ipc_put_u32(w,p->remaining)) return false;
    if(!nb_ipc_put_u32(w,p->choice)) return false;
    if(!text(w,p->info,sizeof p->info)) return false;
    if(!text(w,p->resolver,sizeof p->resolver)) return false;
    return p->slot<=MAX_ROUTES && p->field<=SAVE_FIELD && p->command<=CUSTOM_DNS &&
        p->remaining<=TRIAL_SECONDS && p->choice<=4 && write_Route(w,&p->draft) && write_Route(w,&p->trial);
}
static bool write_Config(nb_ipc_writer *w, const Config *v) {
    if(!nb_ipc_put_u32(w,(uint32_t)v->revision)) return false;
    if(!nb_ipc_put_u32(w,(uint32_t)v->mode)) return false;
    if(!nb_ipc_put_u32(w,(uint32_t)v->presets)) return false;
    if(!nb_ipc_put_u32(w,(uint32_t)v->resolver)) return false;
    if(!nb_ipc_put_u32(w,(uint32_t)v->nr)) return false;
    if(!nb_ipc_put_u32(w,(uint32_t)v->nl)) return false;
    if(!nb_ipc_put_u32(w,(uint32_t)v->np)) return false;
    if(!nb_ipc_put_u32(w,(uint32_t)v->manual)) return false;
    if(!nb_ipc_put_u32(w,(uint32_t)v->expires)) return false;
    if((uint32_t)v->nr>MAX_PERSONAL) return false;
    for(unsigned i=0;i<(unsigned)v->nr;i++)
        if(!write_Rule(w,&v->rules[i])) return false;
    if((uint32_t)v->nl>MAX_LISTS) return false;
    for(unsigned i=0;i<(unsigned)v->nl;i++)
        if(!write_List(w,&v->lists[i])) return false;
    if((uint32_t)v->np>MAX_PROFILES) return false;
    for(unsigned i=0;i<(unsigned)v->np;i++)
        if(!write_Profile(w,&v->profiles[i])) return false;
    return write_Routing(w,&v->routes);
}
static bool write_Status(nb_ipc_writer *w, const Status *v) {
    if(!nb_ipc_put_u32(w,(uint32_t)v->revision)) return false;
    if(!nb_ipc_put_u32(w,(uint32_t)v->errors)) return false;
    if(!nb_ipc_put_u32(w,(uint32_t)v->mode)) return false;
    if(!nb_ipc_put_u32(w,(uint32_t)v->active)) return false;
    if(!nb_ipc_put_u32(w,(uint32_t)v->count)) return false;
    if(!nb_ipc_put_u32(w,(uint32_t)v->blocked)) return false;
    if(!nb_ipc_put_u32(w,(uint32_t)v->failed)) return false;
    if(!nb_ipc_put_u32(w,(uint32_t)v->used)) return false;
    if(!nb_ipc_put_u32(w,(uint32_t)v->session)) return false;
    if(!nb_ipc_put_u32(w,(uint32_t)v->manual)) return false;
    if(!nb_ipc_put_u32(w,(uint32_t)v->detector)) return false;
    if(!nb_ipc_put_u32(w,(uint32_t)v->dns4_error)) return false;
    if(!nb_ipc_put_u32(w,(uint32_t)v->dns6_error)) return false;
    if(!text(w,v->foreground,sizeof v->foreground)) return false;
    if(!text(w,v->label,sizeof v->label)) return false;
    for(unsigned i=0;i<MAX_PROFILES;i++) {
        if(!nb_ipc_put_u32(w,v->games[i].seconds)) return false;
        if(!nb_ipc_put_u32(w,v->games[i].queries)) return false;
        if(!nb_ipc_put_u32(w,v->games[i].denied)) return false;
        if(!nb_ipc_put_u32(w,v->games[i].routed)) return false;
    }
    if((uint32_t)v->used>RECENT) return false;
    for(unsigned i=0;i<(unsigned)v->used;i++)
        if(!write_Event(w,&v->events[i])) return false;
    return true;
}
static bool write_UpdateState(nb_ipc_writer *w, const UpdateState *v) {
    if(!nb_ipc_put_u32(w,(uint32_t)v->enabled)) return false;
    if(!nb_ipc_put_u32(w,(uint32_t)v->automatic)) return false;
    if(!nb_ipc_put_u32(w,(uint32_t)v->managed)) return false;
    if(!nb_ipc_put_u32(w,(uint32_t)v->available)) return false;
    if(!nb_ipc_put_u32(w,(uint32_t)v->backup)) return false;
    if(!nb_ipc_put_u32(w,(uint32_t)v->pending)) return false;
    if(!nb_ipc_put_u32(w,(uint32_t)v->busy)) return false;
    if(!text(w,v->latest,sizeof v->latest)) return false;
    if(!text(w,v->previous,sizeof v->previous)) return false;
    if(!text(w,v->status,sizeof v->status)) return false;
    return true;
}
static bool write_apps(nb_ipc_writer *w, const AppPage *p) {
    if(!nb_ipc_put_u32(w,p->purpose)) return false;
    if(!nb_ipc_put_u32(w,p->total)) return false;
    if(!nb_ipc_put_u32(w,p->first)) return false;
    if(!nb_ipc_put_u32(w,p->shown)) return false;
    if(!nb_ipc_put_u32(w,p->cursor)) return false;
    if(!nb_ipc_put_u32(w,p->loading)) return false;
    if(!nb_ipc_put_u32(w,p->flags)) return false;
    if(p->purpose>DIAG_APP || p->total>APP_LIMIT || p->first>p->total || p->first%TILE_COUNT ||
       p->shown>TILE_COUNT || p->shown>p->total-p->first || p->flags>15 || p->loading>1 ||
       (p->shown?p->cursor>=p->shown:p->cursor!=0)) return false;
    for(unsigned i=0;i<TILE_COUNT && i<p->shown;i++) {
        const AppTile *t=p->tiles+i;
        if(!nb_ipc_put_u32(w,t->icon)) return false;
        if(!text(w,t->id,sizeof t->id)) return false;
        if(!text(w,t->name,sizeof t->name)) return false;
        if(t->icon>1 || strlen(t->id)!=9 || !*t->name) return false;
        if(t->icon) {
            if(w->pos>w->size || TILE_BYTES>w->size-w->pos) return false;
            memcpy(w->data+w->pos,t->rgb,TILE_BYTES);
            w->pos+=TILE_BYTES;
        }
    }
    return true;
}
static bool write_diag(nb_ipc_writer *w, const DiagPage *p) {
    if(!nb_ipc_put_u32(w,p->mode)) return false;
    if(!nb_ipc_put_u32(w,p->elapsed)) return false;
    if(!nb_ipc_put_u32(w,p->total)) return false;
    if(!nb_ipc_put_u32(w,p->blocked)) return false;
    if(!nb_ipc_put_u32(w,p->errors)) return false;
    if(!nb_ipc_put_u32(w,p->psn)) return false;
    if(!nb_ipc_put_u32(w,p->omitted)) return false;
    if(!nb_ipc_put_u32(w,p->issues)) return false;
    if(!nb_ipc_put_u32(w,p->index)) return false;
    if(!nb_ipc_put_u32(w,p->matches)) return false;
    if(!nb_ipc_put_u32(w,p->shown)) return false;
    if(!nb_ipc_put_u32(w,p->confirm)) return false;
    if(!text(w,p->target,sizeof p->target)) return false;
    if(p->shown>DIAG_PAGE) return false;
    for(unsigned i=0;i<p->shown;i++) {
        const DiagRow *r=&p->rows[i];
        if(!nb_ipc_put_u32(w,r->type)) return false;
        if(!nb_ipc_put_u32(w,r->reason)) return false;
        if(!nb_ipc_put_u32(w,r->result)) return false;
        if(!nb_ipc_put_u32(w,r->rcode)) return false;
        if(!nb_ipc_put_u32(w,r->hits)) return false;
        if(!nb_ipc_put_u32(w,r->second)) return false;
        if(!nb_ipc_put_u32(w,r->last)) return false;
        if(!text(w,r->destination,sizeof r->destination)) return false;
        if(!text(w,r->domain,sizeof r->domain)) return false;
        if(!text(w,r->source,sizeof r->source)) return false;
        if(!text(w,r->title,sizeof r->title)) return false;
    }
    return true;
}
static bool write_UI(nb_ipc_writer *w, const UI *v) {
    if(!write_Config(w,&v->cfg)) return false;
    if(!nb_ipc_put_u32(w,v->cfg.refresh)) return false;
    if(!nb_ipc_put_u32(w,v->cfg.quiet)) return false;
    if(!nb_ipc_put_u32(w,v->tools.cursor)) return false;
    if(!nb_ipc_put_u32(w,v->tools.duration)) return false;
    if(!nb_ipc_put_u32(w,v->tools.remaining)) return false;
    if(!nb_ipc_put_u32(w,v->tools.timers)) return false;
    if(!nb_ipc_put_u32(w,v->tools.suggestions)) return false;
    if(!text(w,v->tools.search,sizeof v->tools.search)) return false;
    if(!text(w,v->tools.health,sizeof v->tools.health)) return false;
    if(!text(w,v->tools.filtering,sizeof v->tools.filtering)) return false;
    if(!text(w,v->tools.schedule,sizeof v->tools.schedule)) return false;
    if(!write_UpdateState(w,&v->updates)) return false;
    // A dismissed editor may still contain private text or file names.
    static const Profile blank_profile={0};
    static const Event blank_event={0};
    if(!write_Profile(w,v->dialog==EDIT_PROFILE?&v->draft:&blank_profile)) return false;
    if(!write_Status(w,&v->live)) return false;
    if(!write_Event(w,v->dialog==INSPECT?&v->inspected:&blank_event)) return false;
    if(!nb_ipc_put_u32(w,(uint32_t)v->update_row)) return false;
    if(!nb_ipc_put_u32(w,(uint32_t)v->edit_row)) return false;
    if(!nb_ipc_put_u32(w,(uint32_t)v->private_import)) return false;
    if(!nb_ipc_put_u32(w,(uint32_t)v->damaged)) return false;
    if(!nb_ipc_put_u32(w,(uint32_t)v->upper)) return false;
    if(!nb_ipc_put_u32(w,(uint32_t)v->continue_dns)) return false;
    if(!nb_ipc_put_u32(w,(uint32_t)v->tab)) return false;
    if(!nb_ipc_put_u32(w,(uint32_t)v->row)) return false;
    if(!nb_ipc_put_u32(w,(uint32_t)v->col)) return false;
    if(!nb_ipc_put_u32(w,(uint32_t)v->dialog)) return false;
    if(!nb_ipc_put_u32(w,(uint32_t)v->action)) return false;
    if(!nb_ipc_put_u32(w,(uint32_t)v->key)) return false;
    if((uint32_t)v->nfiles>FILES) return false;
    unsigned count=v->dialog==PICK?(unsigned)v->nfiles:0;
    if(!nb_ipc_put_u32(w,count?(uint32_t)v->file:0)) return false;
    if(!nb_ipc_put_u32(w,count)) return false;
    if(!nb_ipc_put_u32(w,(uint32_t)v->message_until)) return false;
    if(!nb_ipc_put_u32(w,(uint32_t)v->now)) return false;
    if(v->dialog==TYPING) {
        if(!text(w,v->input,sizeof v->input)) return false;
    } else if(!nb_ipc_put_text(w,"",0)) return false;
    if(!text(w,v->message,sizeof v->message)) return false;
    for(unsigned i=0;i<count;i++)
        if(!text(w,v->files[i],sizeof v->files[i])) return false;
    if(v->dialog==APP_PICKER) return write_apps(w,&v->apps);
    if(v->dialog>=ROUTE_LIST && !write_RoutePanel(w,&v->routing)) return false;
    if(v->dialog==DIAGNOSTICS || v->dialog==LOOKUP_MENU)
        return (v->tab==LOG || v->tab==PROFILES) && write_diag(w,&v->diag);
    return true;
}
bool nb_state_export(nb_ipc_writer *writer, const UI *ui) {
    if(!writer || !ui || writer->pos>writer->size) return false;
    nb_ipc_writer tmp=*writer;
    if(!nb_ipc_put_u32(&tmp,NB_STATE_SCHEMA) || !write_UI(&tmp,ui) ||
       tmp.pos-writer->pos>NB_IPC_MAX_PAYLOAD) return false;
    *writer=tmp;
    return true;
}
