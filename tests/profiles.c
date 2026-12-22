#include "ui.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void enter(UI *u,const char *s) {
    for(;*s;s++) type_char(u,*s);
    step(u,OPTIONS);
}
static void check(const Config *c,const char *host,unsigned id,int result) {
    Policy *p=compile_policy(c);
    assert(p);
    assert(session_decide(p,host,id)==result);
    release_policy(p);
}
int main(void) {
    static UI u;
    assert(init_dirs());
    defaults(&u.cfg);
    // Import two lists using the profile-only toggle.
    step(&u,NEXT);step(&u,NEXT);step(&u,LEFT);step(&u,ACCEPT);
    assert(u.private_import);
    step(&u,LEFT);step(&u,ACCEPT);enter(&u,"filters.example.org/unused");
    char a[]="unrelated.example.org\n";
    finish_import(&u,a,"");
    step(&u,UP);step(&u,RIGHT);step(&u,ACCEPT);enter(&u,"filters.example.org/video");
    char b[]="video.example.org\n";
    finish_import(&u,b,"");
    assert(u.cfg.nl==2 && !u.cfg.lists[1].enabled);
    step(&u,NEXT);step(&u,NEXT);
    assert(u.tab==PROFILES);
    step(&u,ACCEPT);step(&u,SQUARE);enter(&u,"YouTube");
    assert(u.dialog==EDIT_PROFILE);
    step(&u,RIGHT);step(&u,DOWN);step(&u,ACCEPT);step(&u,SQUARE);enter(&u,"demo00001");
    step(&u,OPTIONS);
    assert(u.dialog==EDIT_PROFILE && !u.cfg.np); // no list chosen
    step(&u,DOWN);step(&u,DOWN);step(&u,ACCEPT);step(&u,OPTIONS);
    assert(u.dialog==NORMAL && u.cfg.np==1);
    Config c;
    assert(read_config(&c,STATE) && c.np==1);
    assert(!strcmp(c.profiles[0].name,"YouTube"));
    assert(c.profiles[0].mask==2 && !strcmp(c.profiles[0].title,"DEMO00001"));
    assert(session_for(&c,"DEMO00001",100)==1 && !session_for(&c,"DEMO00002",100));
    check(&c,"video.example.org",0,PASS);
    check(&c,"cdn.video.example.org",1,SESSION_BLOCK);
    check(&c,"unrelated.example.org",1,PASS);
    check(&c,"notvideo.example.org",1,PASS);
    for(unsigned mode=STANDARD;mode<=DENY_DNS;mode++) {
        c.profiles[0].mode=mode;
        check(&c,"fuk01.ps5.update.playstation.net",1,UPDATES);
        check(&c,"telemetry-console.api.playstation.com",1,METRICS);
        check(&c,"smetrics.aem.playstation.com",1,METRICS);
    }
    c.profiles[0].mode=ONLY_LIST;
    check(&c,"video.example.org",1,PASS);
    check(&c,"other.example.net",1,SESSION_BLOCK);
    c.profiles[0].mode=DENY_DNS;
    check(&c,"video.example.org",1,SESSION_BLOCK);
    c.profiles[0].mode=STANDARD;
    check(&c,"video.example.org",1,PASS);
    c.mode=LOCK;
    assert(!session_for(&c,"DEMO00001",100));
    check(&c,"video.example.org",1,LOCKED);
    c.mode=FILTER;
    c.profiles[1]=c.profiles[0];c.np=2;
    strcpy(c.profiles[1].name,"Another game");
    assert(!save_config(&c));  // title collision
    c.profiles[1].title[0]=0;
    assert(profiles_valid(&c));
    c.manual=2;c.expires=900;
    assert(session_for(&c,"DEMO00001",899)==2);
    assert(session_for(&c,"DEMO00001",900)==1);
    assert(!session_for(&c,"",900));
    drop_profile(&c,0);assert(c.manual==1);
    drop_profile(&c,0);assert(!c.manual && !c.expires);
    step(&u,TRIANGLE);assert(!u.cfg.manual);
    step(&u,ACCEPT);assert(u.cfg.manual==1 && manual_active(&u));
    assert(read_config(&c,STATE) && c.manual==1 && c.expires==u.cfg.expires);
    step(&u,TRIANGLE);assert(!u.cfg.manual);
    step(&u,PREV);step(&u,PREV);step(&u,DOWN);step(&u,DOWN);
    step(&u,SQUARE);assert(u.dialog==NORMAL && u.cfg.nl==2);
    step(&u,UP);step(&u,SQUARE);step(&u,ACCEPT);
    assert(u.cfg.nl==1 && u.cfg.profiles[0].mask==1);
    step(&u,TRIANGLE);
    char updated[]="new.example.org\n";
    finish_import(&u,updated,"");
    assert(read_config(&c,STATE) && c.profiles[0].mask==1 && !c.lists[0].enabled);
    check(&c,"new.example.org",0,PASS);
    check(&c,"new.example.org",1,SESSION_BLOCK);
    check(&c,"video.example.org",1,PASS);
    puts("PASS  profile editing, scoping, title conflicts, timer, global protection, removal and refresh");
}
