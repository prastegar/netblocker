#include "ui.h"
#include "routing.h"
#include <ctype.h>
#include <dirent.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static const char *keyboard[]={NB_KEYBOARD};

void notify(UI *u,const char *s) {
    snprintf(u->message,sizeof u->message,"%s",s);
    u->message_until=u->now+4200;
}
static bool commit(UI *u,Config *c) {
    if(u->damaged || !save_config(c)) {
        prune_cache(c,&u->cfg);
        notify(u,"Save failed. Check policy.txt, storage and list limits.");
        return false;
    }
    prune_cache(&u->cfg,c);
    u->cfg=*c;
    notify(u,"Saved");
    return true;
}
static void add_rule(UI *u,const char *s,bool allow) {
    Config next=u->cfg;
    unsigned i=0;
    for(;i<next.nr;i++) if(!strcmp(next.rules[i].domain,s)) break;
    if(i==MAX_PERSONAL){notify(u,"Personal rule limit reached");return;}
    if(i==next.nr) next.nr++;
    next.rules[i].allow=allow;
    strcpy(next.rules[i].domain,s);
    if(commit(u,&next)){
        if(timed_left(s,route_clock())) timed_set(s,0,route_clock());
        u->dialog=NORMAL;
        u->tab=RULES;u->row=(int)i+1;
    }
}
static void start_import(UI *u,const char *source,bool remote,int idx) {
    if(idx<0 && u->cfg.nl>=MAX_LISTS){notify(u,"Remove a list first. Limit is 24.");return;}
    u->pending_idx=idx;u->pending_remote=remote;
    strcpy(u->pending_source,source);
    if(remote) strcpy(u->pending_path,source);
    else snprintf(u->pending_path,sizeof u->pending_path,INBOX "/%.255s",source);
    u->ready=true;u->dialog=WORKING;
}
void finish_import(UI *u,char *bytes,const char *error) {
    u->dialog=NORMAL;u->ready=false;
    if(!bytes){notify(u,error);return;}
    // A one-line HTTPS address in a local .txt is a shortcut. Ask the
    // user to review it in the keyboard before starting any download.
    if(!u->pending_remote && !strncmp(bytes,"https://",8)) {
        bytes[strcspn(bytes,"\r\n")]=0;
        if(is_remote(bytes)) {
            strcpy(u->input,bytes);u->action=ADD_URL;u->dialog=TYPING;
            u->key=51;u->upper=false;
            notify(u,"Review the URL before connecting");
            return;
        }
    }
    Config next=u->cfg;
    unsigned skipped=0;
    if(!import_list(&next,u->pending_source,u->pending_remote,bytes,u->pending_idx,&skipped)) {
        notify(u,"Import rejected. Check domains, file size and free space.");
        return;
    }
    if(u->pending_idx<0 && u->private_import) next.lists[next.nl-1].enabled=false;
    if(commit(u,&next)) {
        u->row=u->pending_idx<0?(int)next.nl:u->pending_idx+1;
        char msg[110];
        snprintf(msg,sizeof msg,"%u entries saved  /  %u unsupported lines skipped",
                 next.lists[u->row-1].count,skipped);
        notify(u,msg);
    }
}
static int sort_names(const void *a,const void *b) {return strcasecmp(a,b);}
static void pick(UI *u) {
    u->nfiles=u->file=0;
    DIR *d=opendir(INBOX);
    if(!d){notify(u,"Import folder unavailable");return;}
    struct dirent *e;
    while((e=readdir(d)) && u->nfiles<FILES) {
        size_t n=strlen(e->d_name);
        if(n>4 && n<256 && !strcasecmp(e->d_name+n-4,".txt"))
            strcpy(u->files[u->nfiles++],e->d_name);
    }
    closedir(d);
    qsort(u->files,(size_t)u->nfiles,sizeof u->files[0],sort_names);
    u->dialog=PICK;
}
static void type_start(UI *u,int action) {
    u->dialog=TYPING;u->action=action;u->key=0;u->upper=false;
    strcpy(u->input,action==ADD_URL?"https://":"");
}
void type_char(UI *u,char ch) {
    size_t n=strlen(u->input);
    unsigned cap=u->action==ROUTE_IPV4?16:(u->action==ROUTE_IPV6 || u->action==DNS_ADDRESS)?IP_TEXT:
        (u->action==SET_LABEL || u->action==ROUTE_NAME)?LABEL:(u->action==SET_TITLE || u->action==ROUTE_TITLE)?10:u->action==ADD_URL?SOURCE:NAME;
    if(u->action==SET_TITLE || u->action==ROUTE_TITLE) ch=(char)toupper((unsigned char)ch);
    if(u->dialog==TYPING && (ch>=33 || (ch==' ' && (u->action==SET_LABEL || u->action==ROUTE_NAME || u->action==SEARCH_LOG) && n)) && ch<127 && n+1<cap) {
        u->input[n]=ch;u->input[n+1]=0;
    }
}
static void routing_open(UI *u) {
    u->routing=(RoutePanel){.slot=MAX_ROUTES};
    u->route_origin=NORMAL;
    u->dialog=ROUTE_LIST;
}
static void route_edit(UI *u,unsigned slot) {
    RoutePanel *p=&u->routing;
    p->draft=slot<MAX_ROUTES && slot<u->cfg.routes.count?u->cfg.routes.items[slot]:(Route){.enabled=1};
    p->slot=slot;p->field=HOST_FIELD;p->info[0]=0;
    u->dialog=ROUTE_EDIT;
}
static void route_text(UI *u,int action) {
    Route *r=&u->routing.draft;
    const char *s=action==ROUTE_HOST?r->domain:action==ROUTE_IPV4?r->v4:
        action==ROUTE_IPV6?r->v6:action==ROUTE_TITLE?r->title:action==ROUTE_NAME?r->name:u->cfg.routes.custom;
    type_start(u,action);
    strcpy(u->input,s);
    u->upper=action==ROUTE_TITLE;
}
static void route_submit(UI *u) {
    RoutePanel *p=&u->routing;
    Route *r=&p->draft;
    char *s=u->input;
    if(u->action==DNS_ADDRESS) {
        if(*s && !route_ip(s,0)) {notify(u,"Use a unicast DNS server IP, or clear to restore the preset.");return;}
        strcpy(p->resolver,s);p->command=CUSTOM_DNS;u->dialog=ROUTE_REVIEW;return;
    }
    if(u->action==ROUTE_HOST) {
        if(!normalize(s) || strchr(s,'_') || route_protected(s)) {notify(u,"Invalid or protected hostname.");return;}
        strcpy(r->domain,s);
    } else if(u->action==ROUTE_TITLE) {
        if(*s && !valid_title(s)) {notify(u,"Use four letters and five digits or leave blank.");return;}
        strcpy(r->title,s);
    } else if(u->action==ROUTE_NAME) {
        if(strlen(s)>=LABEL) {notify(u,"Name too long.");return;}
        strcpy(r->name,s);
    } else {
        if(*s && !route_ip(s,u->action==ROUTE_IPV4?4:6)) {notify(u,"Use a valid address without a port.");return;}
        strcpy(u->action==ROUTE_IPV4?r->v4:r->v6,s);
    }
    u->dialog=ROUTE_EDIT;
    if(p->field<ENABLE_FIELD) p->field++;
}
static void route_review(UI *u,unsigned cmd) {
    RoutePanel *p=&u->routing;
    const Routing *set=&u->cfg.routes;
    p->command=cmd;p->info[0]=0;
    if(cmd==SAVE_ROUTE || cmd==TEST_ROUTE) {
        const char *problem=route_problem(&p->draft);
        if(problem) {notify(u,problem);return;}
        if(u->damaged || u->live.errors) {notify(u,"Restore the working policy before adding redirects.");return;}
        if(cmd==TEST_ROUTE && (set->paused || u->cfg.mode!=FILTER || trial_read(NULL,route_clock()))) {
            notify(u,"Use Filter mode, resume redirects and stop any current test first.");return;
        }
        if(cmd==SAVE_ROUTE && p->slot==MAX_ROUTES && set->count>=MAX_ROUTES) {
            notify(u,"Redirect limit reached. Remove an existing rule first.");return;
        }
        for(unsigned i=0;i<set->count;i++) {
            if(i==p->slot) continue;
            const Route *other=set->items+i;
            if(route_same(other,&p->draft)) {notify(u,"Duplicate host, scope and match. Edit the existing redirect.");return;}
            if(other->enabled && route_overlap(other,&p->draft))
                snprintf(p->info,sizeof p->info,"Overlaps rule %u. Title scope wins, then exact match, then longest suffix.",i+1);
        }
        Policy *effective=compile_policy(&u->cfg);
        if(!effective) {notify(u,"Cannot verify current policy. Check saved lists.");return;}
        unsigned session=session_for(&u->cfg,*p->draft.title?p->draft.title:u->live.foreground,time(NULL));
        int reason=session_decide(effective,p->draft.domain,session);
        release_policy(effective);
        if(u->cfg.mode!=FILTER || set->paused) strcpy(p->info,"Inactive until Filter mode and redirects are enabled.");
        else if(reason>=PERSONAL) {
            if(cmd==TEST_ROUTE && !p->draft.children) {notify(u,"Blocked by policy. A redirect cannot override this block.");return;}
            strcpy(p->info,"This hostname is blocked under the selected policy. Blocking wins.");
        } else if(!*p->info && *p->draft.title && u->live.detector!=2)
            strcpy(p->info,"Title detection required. The rule stays inactive without a matching signal.");
    }
    u->dialog=ROUTE_REVIEW;
}
static void route_confirm(UI *u) {
    RoutePanel *p=&u->routing;
    unsigned cmd=p->command;
    Config next=u->cfg;
    Routing *s=&next.routes;
    if(cmd==TEST_ROUTE) {
        if(!trial_start(&p->draft,route_clock())) {notify(u,"Stop the current test first.");return;}
        p->cursor=TRIAL_ITEM;p->slot=MAX_ROUTES;
        u->dialog=ROUTE_LIST;notify(u,"Test started for five minutes. Saved rules are unchanged.");return;
    }
    if(cmd==EXPORT_ROUTES) {
        notify(u,routes_export(s)?"Saved " ROUTE_OUT:"Export failed. Check saved redirects and storage.");
        u->dialog=ROUTE_LIST;return;
    }
    if(cmd==IMPORT_ROUTES) {
        if(!routes_import(s)) {notify(u,"Check import/routes.nbr for missing, invalid or duplicate rules.");return;}
    } else if(cmd==PAUSE_ROUTES) s->paused=!s->paused;
    else if(cmd==CUSTOM_DNS) strcpy(s->custom,p->resolver);
    else if(cmd==DELETE_ROUTE) {
        if(p->slot>=s->count) return;
        s->count--;
        memmove(s->items+p->slot,s->items+p->slot+1,(s->count-p->slot)*sizeof(Route));
    } else if(cmd==SAVE_ROUTE) {
        unsigned i=p->slot==MAX_ROUTES?s->count:p->slot;
        if(i>=MAX_ROUTES || i>s->count) return;
        if(i==s->count) s->count++;
        s->items[i]=p->draft;
    } else return;
    if(!commit(u,&next)) return;
    if(cmd==SAVE_ROUTE || cmd==DELETE_ROUTE || s->paused) trial_stop();
    if(cmd==SAVE_ROUTE) p->cursor=FIRST_ROUTE+(p->slot==MAX_ROUTES?s->count-1:p->slot);
    if(cmd==DELETE_ROUTE && p->cursor>=FIRST_ROUTE+s->count) p->cursor--;
    if(cmd==IMPORT_ROUTES) notify(u,"Imported redirects are disabled. Review each before enabling.");
    p->slot=MAX_ROUTES;
    u->dialog=ROUTE_LIST;
}
static void browse(UI *u,unsigned purpose) {
    memset(&u->apps,0,sizeof u->apps);
    u->apps.purpose=purpose;u->apps.loading=1;
    u->catalog_request=u->catalog_reload=true;
    u->dialog=APP_PICKER;
}
static void route_input(UI *u,int k) {
    RoutePanel *p=&u->routing;
    Routing *s=&u->cfg.routes;
    if(u->dialog==ROUTE_REVIEW) {
        if(k==BACK) u->dialog=p->command<=TEST_ROUTE?ROUTE_EDIT:ROUTE_LIST;
        if(k==ACCEPT) route_confirm(u);
        return;
    }
    if(u->dialog==ROUTE_LIST) {
        if(k==BACK) {u->dialog=u->route_origin;return;}
        if(k==UP && p->cursor) p->cursor--;
        if(k==DOWN && p->cursor+1<FIRST_ROUTE+s->count) p->cursor++;
        if(k==OPTIONS) {route_review(u,PAUSE_ROUTES);return;}
        if(k==TRIANGLE && p->cursor==TRIAL_ITEM) {
            Route current;
            if(!trial_read(&current,route_clock())) {notify(u,"No running test.");return;}
            unsigned i=0;
            while(i<s->count && !route_same(&current,s->items+i)) i++;
            route_edit(u,i<s->count?i:MAX_ROUTES);
            p->draft=current;p->field=SAVE_FIELD;
            return;
        }
        if(p->cursor>=FIRST_ROUTE) {
            unsigned i=p->cursor-FIRST_ROUTE;
            if(k==ACCEPT) route_edit(u,i);
            if(k==SQUARE) {p->slot=i;p->draft=s->items[i];route_review(u,DELETE_ROUTE);}
        } else if(k==ACCEPT) {
            switch(p->cursor) {
            case NEW_ROUTE:route_edit(u,MAX_ROUTES);break;
            case MASTER_SWITCH:route_review(u,PAUSE_ROUTES);break;
            case UPSTREAM_DNS:route_text(u,DNS_ADDRESS);break;
            case LOAD_ROUTES:route_review(u,IMPORT_ROUTES);break;
            case WRITE_ROUTES:route_review(u,EXPORT_ROUTES);break;
            case TRIAL_ITEM:
                if(trial_read(NULL,route_clock())) {trial_stop();notify(u,"Test stopped. Saved rules apply again.");}
                else notify(u,"Start a five-minute test from the redirect editor.");
                break;
            }
        }
        return;
    }
    if(k==BACK) {u->dialog=ROUTE_LIST;return;}
    if(k==UP && p->field) p->field--;
    if(k==DOWN && p->field<SAVE_FIELD) p->field++;
    if(k==TRIANGLE || k==OPTIONS || (k==ACCEPT && p->field==SAVE_FIELD)) {
        route_review(u,k==TRIANGLE?TEST_ROUTE:SAVE_ROUTE);return;
    }
    if(k==ACCEPT && p->field==TITLE_FIELD) {browse(u,ROUTE_APP);return;}
    if(k==ACCEPT && p->field<=LABEL_FIELD) route_text(u,ROUTE_HOST+p->field);
    if(k==ACCEPT || k==LEFT || k==RIGHT) {
        if(p->field==SUB_FIELD || p->field==ENABLE_FIELD) {
            uint32_t *value=p->field==SUB_FIELD?&p->draft.children:&p->draft.enabled;
            *value=k==ACCEPT?!*value:k==RIGHT;
        }
        if(p->field==TITLE_FIELD && k!=ACCEPT) {
            const char *ids[MAX_PROFILES+1]={""};unsigned n=1,idx=0;
            for(unsigned i=0;i<u->cfg.np;i++) {
                const char *id=u->cfg.profiles[i].title;
                if(*id) {if(!strcmp(id,p->draft.title)) idx=n;ids[n++]=id;}
            }
            strcpy(p->draft.title,ids[(idx+(k==LEFT?n-1:1))%n]);
        }
    }
    if(k==SQUARE && p->field==TITLE_FIELD) p->draft.title[0]=0;
}
static void lookup_input(UI *u,int k) {
    RoutePanel *p=&u->routing;
    const DiagRow *d=&u->diag.rows[u->diag.index%DIAG_PAGE];
    if(k==BACK) {u->dialog=DIAGNOSTICS;return;}
    if(k==UP && p->choice) p->choice--;
    if(k==DOWN && p->choice<4) p->choice++;
    if(k!=ACCEPT) return;
    if(!p->choice) {
        if(route_protected(d->domain)) {notify(u,"This domain is protected from redirects.");return;}
        routing_open(u);u->route_origin=DIAGNOSTICS;
        route_edit(u,MAX_ROUTES);strcpy(p->draft.domain,d->domain);
        strcpy(p->draft.title,d->title);p->field=IPV4_FIELD;
        for(unsigned i=0;i<u->cfg.routes.count;i++) if(route_same(&p->draft,u->cfg.routes.items+i)) {
            route_edit(u,i);p->cursor=FIRST_ROUTE+i;break;
        }
    } else if(p->choice==1) {
        if(d->result==DIAG_DENIED || u->damaged || u->live.errors || u->live.revision!=u->cfg.revision)
            strcpy(p->info,"Blocked or pending policy. No query sent.");
        else compare_dns(&u->cfg,d->domain,u->live.foreground,d->type,p->info);
    } else if(p->choice==4) {
        if(!valid_title(d->title)) {notify(u,"No foreground title was reported for this lookup.");return;}
        unsigned i=0;
        while(i<u->cfg.np && strcmp(u->cfg.profiles[i].title,d->title)) i++;
        if(i==MAX_PROFILES) {notify(u,"Profile limit reached.");return;}
        u->tab=PROFILES;u->row=i<u->cfg.np?(int)i+1:0;u->col=0;
        u->draft=i<u->cfg.np?u->cfg.profiles[i]:(Profile){0};
        strcpy(u->draft.title,d->title);u->edit_row=0;u->dialog=EDIT_PROFILE;
    } else {
        memset(&u->inspected,0,sizeof u->inspected);
        u->tools.duration=0;
        strcpy(u->inspected.domain,d->domain);u->col=p->choice==3;u->dialog=INSPECT;
    }
}
static void typing(UI *u,int k) {
    int pos=u->key, r=pos/10;
    if(k==LEFT || k==RIGHT) {
        int n=r==5?2:10;
        u->key=r*10+(pos%10+(k==LEFT?n-1:1))%n;
    }
    if(k==UP) u->key=r==0?50+(pos>=5):r==5?40+(pos==50?2:7):pos-10;
    if(k==DOWN) u->key=r==5?(pos==50?2:7):r==4?50+(pos>=45):pos+10;
    if(k==SQUARE || (k==ACCEPT && pos==50)) {
        size_t n=strlen(u->input);
        if(n) u->input[n-1]=0;
    }
    if(k==TRIANGLE) u->upper=!u->upper;
    if(k==ACCEPT && pos<50) {
        bool spaces=u->action==SET_LABEL || u->action==ROUTE_NAME || u->action==SEARCH_LOG;
        char c=spaces && pos==49?' ':keyboard[r][pos%10];
        type_char(u,u->upper?(char)toupper((unsigned char)c):c);
    }
    if(k==OPTIONS || (k==ACCEPT && pos==51)) {
        if(u->action==SEARCH_LOG) {
            if(strlen(u->input)>=NAME) return;
            strcpy(u->tools.search,u->input);
            u->dialog=NORMAL;u->row=0;
            return;
        }
        if(u->action>=ROUTE_HOST) {route_submit(u);return;}
        if(u->action==SET_LABEL) {
            size_t n=strlen(u->input);
            while(n && u->input[n-1]==' ') u->input[--n]=0;
            if(!n || n>=LABEL) {notify(u,"Enter a profile name");return;}
            memcpy(u->draft.name,u->input,n+1);
            u->dialog=EDIT_PROFILE;u->edit_row=1;
        } else if(u->action==SET_TITLE) {
            if(*u->input && !valid_title(u->input)) {notify(u,"Use four letters and five digits, or leave empty for manual use");return;}
            memcpy(u->draft.title,u->input,strlen(u->input)+1);
            u->dialog=EDIT_PROFILE;
        } else if(u->action==ADD_URL) {
            if(!is_remote(u->input)) {notify(u,"Enter a direct HTTPS URL with a domain name");return;}
            start_import(u,u->input,true,-1);
        } else {
            if(!normalize(u->input)){notify(u,"Enter a domain such as example.org");return;}
            add_rule(u,u->input,u->action==ADD_ALLOW);
        }
    }
}
static void profile_text(UI *u,int action) {
    type_start(u,action);
    u->upper=action==SET_TITLE;
    strcpy(u->input,action==SET_TITLE?u->draft.title:u->draft.name);
}
bool manual_active(const UI *u) { return timer_active(&u->cfg); }
static void edit_profile(UI *u,int k) {
    int last=(int)u->cfg.nl+3;
    if(k==UP && u->edit_row>0) u->edit_row--;
    if(k==DOWN && u->edit_row<last) u->edit_row++;
    if(u->edit_row==1 && (k==LEFT || k==RIGHT || k==ACCEPT)) {
        u->draft.mode=(u->draft.mode+(k==LEFT?3:1))%4;
        return;
    }
    if(u->edit_row==2 && k==SQUARE) {
        u->draft.title[0]=0;
        return;
    }
    if(k==OPTIONS || (k==ACCEPT && u->edit_row==last)) {
        Config next=u->cfg;
        if(!u->draft.name[0] || u->draft.name[0]==' ') {
            notify(u,"Choose a name for this profile");return;
        }
        if((u->draft.mode==DENY_LIST || u->draft.mode==ONLY_LIST) && !u->draft.mask) {
            notify(u,"Select a list or import a file under Blocklists first");return;
        }
        unsigned idx=u->row?(unsigned)u->row-1:next.np++;
        next.profiles[idx]=u->draft;
        if(!profiles_valid(&next)) {
            notify(u,"Use a unique profile name and title ID");return;
        }
        if(commit(u,&next)) {
            u->dialog=NORMAL;u->row=(int)idx+1;
            notify(u,u->draft.title[0]?"Saved. Open the game in Filter mode to activate this profile.":"Profile saved. A 30-minute session is available.");
        }
    } else if(k==ACCEPT) {
        if(u->edit_row==0) profile_text(u,SET_LABEL);
        else if(u->edit_row==2) browse(u,CHANGE_TITLE);
        else if(u->edit_row>=3) u->draft.mask^=1u<<(u->edit_row-3);
    }
}
static void profile_action(UI *u,int k) {
    if(k==RIGHT && u->row) {
        const Profile *game=&u->cfg.profiles[u->row-1];
        if(!*game->title) {notify(u,"Choose a title in the profile editor first.");return;}
        memset(&u->diag,0,sizeof u->diag);
        strcpy(u->diag.target,game->title);
        u->dialog=DIAGNOSTICS;
        return;
    }
    if(k==SQUARE && u->row) u->dialog=REMOVE;
    if(k==TRIANGLE && u->row) {
        if(manual_active(u) && u->cfg.manual==(unsigned)u->row) {
            Config next=u->cfg;
            next.manual=next.expires=0;
            if(commit(u,&next)) notify(u,"Timer stopped. Automatic profiles can resume.");
        } else if(u->cfg.mode!=FILTER) notify(u,"Choose Filter on Overview before starting a session");
        else u->dialog=START_PROFILE;
    }
    if(k!=ACCEPT) return;
    if(!u->row) {browse(u,NEW_PROFILE);return;}
    u->draft=u->row?u->cfg.profiles[u->row-1]:(Profile){0};
    u->edit_row=0;u->dialog=EDIT_PROFILE;

}

static int last_row(const UI *u) {
    switch(u->tab){
    case HOME:return 4;
    case RULES:return (int)u->cfg.nr;
    case PROFILES:return (int)u->cfg.np;
    case LISTS:return (int)u->cfg.nl;
    default:return u->live.used?(int)u->live.used-1:0;
    }
}
static void reset_column(UI *u) {
    u->col=u->tab==HOME && u->row==0?(int)u->cfg.mode:0;
}
static void diagnostic_input(UI *u,int k) {
    DiagPage *p=&u->diag;
    if(p->mode==DIAG_IDLE && k==SQUARE) {browse(u,DIAG_APP);return;}
    if(p->confirm) {
        if(k==ACCEPT) u->diag_action=DIAG_CLEAR;
        if(k==BACK || k==ACCEPT) p->confirm=0;
    } else if(k==BACK) {
        u->dialog=NORMAL;
        memset(p,0,sizeof *p);
    } else if(k==ACCEPT && p->shown) {
        u->routing=(RoutePanel){.slot=MAX_ROUTES};u->dialog=LOOKUP_MENU;
    } else if(k==TRIANGLE) {
        if(p->mode==DIAG_IDLE) u->diag_action=DIAG_START;
        if(p->mode==DIAG_RUNNING || p->mode==DIAG_ARMED) u->diag_action=DIAG_STOP;
    } else if(k==SQUARE && p->mode==DIAG_STOPPED) p->confirm=1;
    else if(k==UP && p->index) p->index--;
    else if(k==DOWN && p->index+1<p->matches) p->index++;
    else if(k==LEFT || k==RIGHT) {
        if(p->mode!=DIAG_IDLE) {
            p->issues=!p->issues;
            p->index=0;
            return;
        }
        const char *choices[MAX_PROFILES+1]={""};
        unsigned n=1,selected=0;
        for(unsigned i=0;i<u->cfg.np;i++) {
            const char *id=u->cfg.profiles[i].title;
            if(!*id) continue;
            if(!strcmp(id,p->target)) selected=n;
            choices[n++]=id;
        }
        strcpy(p->target,choices[(selected+(k==LEFT?n-1:1))%n]);
    }
}
static void app_input(UI *u,int key) {
    AppPage *p=&u->apps;
    if(key==BACK || key==SQUARE) {
        u->dialog=p->purpose==DIAG_APP?DIAGNOSTICS:p->purpose==ROUTE_APP?ROUTE_EDIT:
            p->purpose==CHANGE_TITLE?EDIT_PROFILE:NORMAL;
        if(key==SQUARE) {
            if(p->purpose==DIAG_APP) u->diag.target[0]=0;
            else if(p->purpose==ROUTE_APP) route_text(u,ROUTE_TITLE);
            else if(p->purpose==CHANGE_TITLE) profile_text(u,SET_TITLE);
            else if(u->cfg.np==MAX_PROFILES) notify(u,"Profile limit reached");
            else {u->row=0;u->draft=(Profile){0};profile_text(u,SET_LABEL);}
        }
        return;
    }
    if(key==TRIANGLE) {browse(u,p->purpose);return;}
    if(key==PREV || key==NEXT) {
        if((key==PREV && !p->first) || (key==NEXT && p->first+TILE_COUNT>=p->total)) return;
        p->first=key==PREV?p->first-TILE_COUNT:p->first+TILE_COUNT;
        p->cursor=p->shown=0;p->loading=1;u->catalog_request=true;return;
    }
    if(!p->shown) return;
    if(key==LEFT && p->cursor) p->cursor--;
    if(key==RIGHT && p->cursor+1<p->shown) p->cursor++;
    if(key==UP && p->cursor>=TILE_COLS) p->cursor-=TILE_COLS;
    if(key==DOWN && p->cursor+TILE_COLS<p->shown) p->cursor+=TILE_COLS;
    if(key!=ACCEPT) return;
    AppTile *t=p->tiles+p->cursor;
    if(!valid_title(t->id)) return;
    if(p->purpose==ROUTE_APP) {
        strcpy(u->routing.draft.title,t->id);
        u->dialog=ROUTE_EDIT;
    } else if(p->purpose==DIAG_APP) {
        strcpy(u->diag.target,t->id);u->dialog=DIAGNOSTICS;
    } else {
        unsigned i=0;
        while(i<u->cfg.np && strcmp(u->cfg.profiles[i].title,t->id)) i++;
        if(p->purpose==CHANGE_TITLE) {
            if(i<u->cfg.np && (unsigned)u->row!=i+1) {notify(u,"This app already has a profile.");return;}
            strcpy(u->draft.title,t->id);
        } else if(i<u->cfg.np) {
            u->draft=u->cfg.profiles[i];u->row=(int)i+1;
        } else {
            if(i>=MAX_PROFILES) {notify(u,"Remove a profile first. The limit is 32.");return;}
            u->row=0;u->draft=(Profile){0};
            strcpy(u->draft.title,t->id);
            snprintf(u->draft.name,LABEL,"%.40s",t->name);
            for(unsigned k=0;k<u->cfg.np;k++) if(!strcasecmp(u->cfg.profiles[k].name,u->draft.name)) {
                snprintf(u->draft.name,LABEL,"%.30s %.9s",t->name,t->id);
                break;
            }
        }
        u->edit_row=1;u->dialog=EDIT_PROFILE;
    }
}
// Do not interrupt an editor, diagnostics or DNS recovery. Later lasts for
// this dashboard session and this release only.
bool offer_update(UI *u) {
    UpdateState *v=&u->updates;
    if(!v->enabled || !v->available || v->busy || v->pending || v->automatic ||
       !*v->latest || !strcmp(u->offered,v->latest) || u->message_until>u->now ||
       (u->dialog!=UPDATE_PANEL && (u->dialog!=NORMAL || u->tab!=HOME))) return false;
    strcpy(u->offered,v->latest);
    u->offer_from_panel=u->dialog==UPDATE_PANEL;
    u->update_row=1; // Later has initial focus, so an extra press cannot install.
    u->dialog=UPDATE_OFFER;
    return true;
}
static void tools_input(UI *u,int k) {
    ToolPanel *p=&u->tools;
    if(u->dialog==TOOL_CONFIRM) {
        if(k==BACK || k==ACCEPT) u->dialog=TOOLS;
        if(k==ACCEPT) {
            if(p->cursor==CLEAR_TIMERS) {timed_clear();p->timers=0;notify(u,"Temporary exceptions cleared");}
            else {u->tool_request=p->cursor+1;u->dialog=TOOL_WORK;}
        }
        return;
    }
    if(k==BACK) {u->dialog=NORMAL;return;}
    if(k==UP && p->cursor) p->cursor--;
    if(k==DOWN && p->cursor+1<TOOL_COUNT) p->cursor++;
    if(k!=ACCEPT && k!=LEFT && k!=RIGHT) return;
    if(p->cursor==REFRESH_LISTS || p->cursor==PROFILE_ALERTS) {
        Config c=u->cfg;
        if(p->cursor==PROFILE_ALERTS) c.quiet=k==ACCEPT?!c.quiet:k==LEFT;
        else c.refresh=(c.refresh+(k==LEFT?3:1))%4;
        commit(u,&c);
    } else if(k==ACCEPT) {
        if(p->cursor==CHECK_DNS) u->tool_request=CHECK_DNS+1;
        else if(p->cursor==CLEAR_TIMERS && !p->timers) notify(u,"No temporary exceptions");
        else u->dialog=TOOL_CONFIRM;
    }
}
void step(UI *u,int k) {
    if(k==NONE || u->dialog==WORKING || u->dialog==TOOL_WORK) return;
    u->message_until=0;
    if(u->dialog==UPDATE_OFFER) {
        const UpdateState *v=&u->updates;
        if(k==LEFT || k==RIGHT) u->update_row=k==RIGHT;
        if(k==BACK || k==ACCEPT) {
            bool install=k==ACCEPT && !u->update_row && v->managed &&
                         v->available && !v->pending && !v->busy;
            u->dialog=install || u->offer_from_panel?UPDATE_PANEL:NORMAL;
            u->update_row=install?2:0;
            if(install) u->request=INSTALL_NEW;
        }
        return;
    }
    if(u->dialog==TOOLS || u->dialog==TOOL_CONFIRM) {tools_input(u,k);return;}
    if(u->dialog==NORMAL && ((u->tab==HOME && k==SQUARE) || (u->tab==LISTS && k==OPTIONS))) {
        u->dialog=TOOLS;u->tools.cursor=u->tab==LISTS?REFRESH_LISTS:CHECK_DNS;return;
    }
    if(u->dialog==NORMAL && u->tab==LOG) {
        if(k==SQUARE) {
            type_start(u,SEARCH_LOG);strcpy(u->input,u->tools.search);return;
        }
        if(k==TRIANGLE) {u->tools.suggestions=!u->tools.suggestions;u->row=0;return;}
        if(k==LEFT && *u->tools.search) {u->tools.search[0]=0;u->row=0;return;}
    }
    if(u->dialog==APP_PICKER) {app_input(u,k);return;}
    if(u->dialog==NORMAL && u->tab==PROFILES && k==OPTIONS) {browse(u,NEW_PROFILE);return;}
    if(u->dialog==LOOKUP_MENU) {lookup_input(u,k);return;}
    if(u->dialog>=ROUTE_LIST) {route_input(u,k);return;}
    if(u->dialog==NORMAL && u->tab==RULES && k==OPTIONS) {routing_open(u);return;}
    if(u->dialog==TYPING && k==BACK && u->action>=ROUTE_HOST) {
        u->dialog=u->action==DNS_ADDRESS?ROUTE_LIST:ROUTE_EDIT;return;
    }
    if(u->dialog==DIAGNOSTICS) {diagnostic_input(u,k);return;}
    if(u->dialog==NORMAL && u->tab==LOG && k==OPTIONS) {
        u->dialog=DIAGNOSTICS;
        return;
    }
    if(u->dialog==DNS_RECOVERY) {
        if(k==LEFT || k==RIGHT) u->continue_dns=!u->continue_dns;
        if(k==BACK || (k==ACCEPT && u->continue_dns)) u->dialog=NORMAL;
        else if(k==ACCEPT) {u->retry_dns=true;notify(u,"Retrying the unavailable DNS listeners");}
        return;
    }
    if(u->dialog==NORMAL && k==TRIANGLE && u->tab==HOME && dns_limited(&u->live)) {
        u->dialog=DNS_RECOVERY;u->continue_dns=false;
        return;
    }
    if(k==BACK) {
#ifdef PS5
        // A dialog can disappear between input and delivery. A late Back
        // must never turn into an exit request in a shell-managed title.
        if(u->dialog==NORMAL) return;
#endif
        if(u->dialog==CONFIRM_NEW || u->dialog==CONFIRM_OLD) {u->dialog=UPDATE_PANEL;return;}
        if(u->dialog==TYPING && (u->action==SET_TITLE || (u->action==SET_LABEL && u->draft.name[0])))
            u->dialog=EDIT_PROFILE;
        else u->dialog=u->dialog==NORMAL?EXIT_APP:NORMAL;
        return;
    }
    if(u->dialog==NORMAL && u->tab==HOME && k==OPTIONS) {
        u->dialog=UPDATE_PANEL;u->update_row=0;return;
    }
    if(u->dialog==CONFIRM_NEW || u->dialog==CONFIRM_OLD) {
        if(k==ACCEPT) {
            u->request=u->dialog==CONFIRM_NEW?INSTALL_NEW:RESTORE_OLD;
            u->dialog=UPDATE_PANEL;
        }
        return;
    }
    if(u->dialog==UPDATE_PANEL) {
        if(k==UP && u->update_row>0) u->update_row--;
        if(k==DOWN && u->update_row<3) u->update_row++;
        const UpdateState *v=&u->updates;
        if(k!=ACCEPT || v->busy || v->pending || !v->enabled) return;
        switch(u->update_row) {
        case 0:u->offered[0]=0;u->request=CHECK_NOW;break;
        case 1:
            if(v->managed) u->request=AUTO_INSTALL;
            else notify(u,"Update the loader ELF and any store dashboard together.");
            break;
        case 2:
            if(v->managed && v->available) u->dialog=CONFIRM_NEW;
            else notify(u,v->managed?"Check for updates first":"Update the loader ELF and any store dashboard together.");
            break;
        case 3:
            if(v->managed && v->backup) u->dialog=CONFIRM_OLD;
            else notify(u,"No verified previous release");
            break;
        }
        return;
    }
    if(u->dialog==EDIT_PROFILE){edit_profile(u,k);return;}
    if(u->dialog==TYPING){typing(u,k);return;}
    if(u->dialog==PICK) {
        if(k==UP && u->file>0) u->file--;
        if(k==DOWN && u->file+1<u->nfiles) u->file++;
        if(k==ACCEPT && u->nfiles) start_import(u,u->files[u->file],false,-1);
        return;
    }
    if(u->dialog==INSPECT) {
        if(k==LEFT || k==RIGHT) u->col=(u->col+(k==RIGHT?1:2))%3;
        if(k==TRIANGLE) {
            u->tools.duration=u->col==2?(u->tools.duration+1)%(u->tools.remaining?4:3):0;
            u->col=2;
        }
        if(k==ACCEPT && u->col==2) {
            static const unsigned duration[]={5,15,30,0};
            unsigned minutes=duration[u->tools.duration];
            if(minutes && u->cfg.mode!=FILTER) {notify(u,"Temporary access requires Filter mode");return;}
            if(!timed_set(u->inspected.domain,minutes,route_clock())) {
                notify(u,"Check the name or clear old timers in Network tools");return;
            }
            u->dialog=NORMAL;u->col=0;
            notify(u,minutes?"Temporary access saved for this host. Profile restrictions still apply.":"Temporary access ended");
            return;
        }
        if(k==ACCEPT) {
            char d[NAME];strcpy(d,u->inspected.domain);
            if(normalize(d)) add_rule(u,d,u->col==1);
            else notify(u,"This name cannot be a personal rule");
        }
        return;
    }
    if(u->dialog!=NORMAL) {
        if(k!=ACCEPT) return;
        Config next=u->cfg;
        if(u->dialog==EXIT_APP) {u->exit=true;return;}
        if(u->dialog==CONFIRM_MODE) {
            next.mode=(unsigned)u->col;
            if(next.mode!=FILTER) next.manual=next.expires=0;
        }
        if(u->dialog==START_PROFILE) {
            time_t now=time(NULL);
            if(now<=0 || now>UINT32_MAX-SESSION_SECONDS) {notify(u,"Check system time");return;}
            next.manual=(unsigned)u->row;
            next.expires=(unsigned)now+SESSION_SECONDS;
        }
        if(u->dialog==REMOVE) {
            unsigned i=(unsigned)u->row-1;
            if(u->tab==RULES) {
                next.nr--;
                memmove(next.rules+i,next.rules+i+1,(next.nr-i)*sizeof(Rule));
            } else if(u->tab==PROFILES) drop_profile(&next,i);
            else drop_list(&next,i);
        }
        if(commit(u,&next)) {
            if(u->row>last_row(u)) u->row=last_row(u);
            reset_column(u);
        }
        u->dialog=NORMAL;return;
    }
    if(k==PREV || k==NEXT) {
        u->tab=(u->tab+(k==NEXT?1:TAB_COUNT-1))%TAB_COUNT;u->row=0;reset_column(u);return;
    }
    if(k==UP || k==DOWN) {
        if(k==UP && u->row>0) u->row--;
        if(k==DOWN && u->row<last_row(u)) u->row++;
        reset_column(u);return;
    }
    if((k==LEFT || k==RIGHT) && !u->row && u->tab!=LOG && u->tab!=PROFILES) {
        int n=3;
        u->col=(u->col+(k==LEFT?n-1:1))%n; return;
    }
    if(u->damaged) {notify(u,"Policy is unreadable. Restore policy.txt before editing.");return;}
    if(u->tab==PROFILES) {profile_action(u,k);return;}
    if(u->tab==HOME && k==ACCEPT) {
        if(!u->row) {
            if((unsigned)u->col!=u->cfg.mode) u->dialog=CONFIRM_MODE;
            else notify(u,"Mode already selected");
        } else {
            Config next=u->cfg;
            if(u->row==4) {
                if(*next.routes.custom) {routing_open(u);u->routing.cursor=UPSTREAM_DNS;route_text(u,DNS_ADDRESS);return;}
                else next.resolver=(next.resolver+1)%3;
            }
            else next.presets ^= 1u<<(u->row-1);
            commit(u,&next);
        }
    } else if(u->tab==RULES || u->tab==LISTS) {
        if(!u->row) {
            if(k!=ACCEPT) return;
            if(u->tab==RULES && u->col==2) routing_open(u);
            else if(u->tab==RULES) type_start(u,u->col?ADD_ALLOW:ADD_BLOCK);
            else if(u->col==2) u->private_import=!u->private_import;
            else if(u->col) type_start(u,ADD_URL);
            else pick(u);
        } else if(k==SQUARE) {
            if(u->tab==LISTS && list_in_use(&u->cfg,(unsigned)u->row-1))
                notify(u,"Detach this list from its profiles before removing it");
            else u->dialog=REMOVE;
        }
        else if(k==ACCEPT) {
            Config next=u->cfg;
            if(u->tab==RULES) {
                Rule *r=&next.rules[u->row-1];r->allow=!r->allow;
            } else {
                List *l=&next.lists[u->row-1];l->enabled=!l->enabled;
            }
            commit(u,&next);
        } else if(k==TRIANGLE && u->tab==LISTS) {
            List *l=&u->cfg.lists[u->row-1];
            if(!l->remote && strchr(l->source,'/')) {notify(u,"Invalid file name");return;}
            start_import(u,l->source,l->remote,u->row-1);
        }
    } else if(u->tab==LOG && k==ACCEPT && u->live.used) {
        u->inspected=u->live.events[u->row];u->dialog=INSPECT;
        u->tools.duration=0;u->col=u->tools.suggestions?2:0;
    }
}

static bool contains_case(const char *text,const char *term) {
    size_t n=strlen(term);
    if(!n) return true;
    for(;*text;text++) if(!strncasecmp(text,term,n)) return true;
    return false;
}
static void filter_log(const UI *u,Status *out,const Status *raw) {
    const ToolPanel *t=&u->tools;
    *out=*raw;
    out->used=0;
    for(unsigned i=0;i<raw->used;i++) {
        const Event *e=raw->events+i;
        if(!contains_case(e->domain,t->search) && !contains_case(e->game,t->search) &&
           !contains_case(game_label(&u->cfg,e->game),t->search)) continue;
        if(!t->suggestions) {out->events[out->used++]=*e;continue;}
        // Group by exact host and observed title. Never suggest relaxing
        // lockdown, update protection or an explicit profile restriction.
        if(!*e->game || (e->reason!=IMPORTED && e->reason!=PERSONAL &&
                          e->reason!=METRICS && e->reason!=NETWORK)) continue;
        unsigned j=0;
        for(;j<out->used;j++) if(!strcmp(e->game,out->events[j].game) &&
                                    !strcmp(e->domain,out->events[j].domain)) break;
        if(j==out->used) {out->events[j]=*e;out->events[j].hits=0;out->used++;}
        out->events[j].hits++;
    }
    if(t->suggestions) {
        unsigned n=0;
        for(unsigned i=0;i<out->used;i++) if(out->events[i].hits>=3) {
            Event item=out->events[i];
            unsigned j=n++;
            while(j && out->events[j-1].hits<item.hits) {
                out->events[j]=out->events[j-1];j--;
            }
            out->events[j]=item;
        }
        out->used=n;
    }
}
bool refresh_activity(UI *u,const Status *latest) {
    Status filtered;
    bool filtering=u->tab==LOG && (*u->tools.search || u->tools.suggestions);
    if(filtering) {filter_log(u,&filtered,latest);latest=&filtered;}
    if(!memcmp(&u->live,latest,sizeof *latest)) return false;
    // Keep an inspected lookup selected as newer records arrive.
    if(u->tab==LOG) {
        if(filtering && u->row>0 && (unsigned)u->row<u->live.used) {
            const Event *old=&u->live.events[u->row];
            for(unsigned i=0;i<latest->used;i++) {
                const Event *e=&latest->events[i];
                if((u->tools.suggestions || e->when==old->when) &&
                   !strcmp(e->domain,old->domain) && !strcmp(e->game,old->game)) {u->row=(int)i;break;}
            }
        } else if(!filtering && u->row>0 && u->live.used && latest->count>u->live.count) {
            unsigned delta=latest->count-u->live.count;
            u->row+=delta<RECENT?(int)delta:RECENT;
        }
        if(u->row>=(int)latest->used) u->row=latest->used?(int)latest->used-1:0;
    }
    if(dns_limited(latest) && !dns_limited(&u->live) && u->dialog==NORMAL) {
        u->dialog=DNS_RECOVERY;
        u->continue_dns=false;
    } else if(!dns_limited(latest) && dns_limited(&u->live)) {
        if(u->dialog==DNS_RECOVERY) u->dialog=NORMAL;
        notify(u,"IPv4 and IPv6 DNS listeners are ready");
    }
    u->live=*latest;
    return true;
}
