#include "render.h"
#include "pairing.h"
#ifndef NB_VERSION
#include "nb_version.h"
#endif
#ifdef NB_RELEASE_LINK
#include "release_qr.h"
#endif
#include "type.h"
#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#define FG 0xf3f8ff
#define MUTED 0x9caec6
#define DIM 0x7d93ae
#define PANEL 0x111f34
#define EDGE 0x25364d
#define GREEN 0x64f3cb
#define DARK 0x061d25
#define CORAL 0xff9d94
#define BLUE 0x88baff
#define AMBER 0xffd186
#define C uint32_t
static const char *modes[]={"Filter","Block all","Allow all"};
static const char *presets[]={"Block system updates","Block telemetry","Block PlayStation Network"};
static const char *reasons[]={"Upstream","Allow rule","Block rule","Blocklist","Updates","Telemetry","PSN","Lockdown","Profile","DNS error","Redirect"};
static const char *session_modes[]={"Standard","Block selected","Only selected","Block all DNS"};
static const char *keyboard[]={NB_KEYBOARD};
static const char *addresses[]={NB_RESOLVERS};
/* A 1600 by 900 layout grid is mapped directly to the drawable. All
   primitives, including text, are rasterized after the transform. */
static int W,H,ox,oy;
static double scale;
static C *pixels,*backdrop;
static int cached=-1;
static const int sizes[]={17,18,21,22,27,34,52};
typedef struct { int x,y,w,h; unsigned char *mask; } Glyph;
static Glyph cache[7][95];

void render_free(void) {
    for(int f=0;f<7;f++) for(int i=0;i<95;i++) free(cache[f][i].mask);
    memset(cache,0,sizeof cache);
    free(pixels); free(backdrop);
    pixels=backdrop=NULL;
    W=H=0; cached=-1;
}
bool render_size(int w,int h) {
    if(w<1 || h<1 || w>8192 || h>8192 || (size_t)w*h>16777216) return false;
    if(W==w && H==h) return true;
    render_free();
    pixels=malloc((size_t)w*h*sizeof *pixels);
    if(!pixels) return false;
    backdrop=malloc((size_t)w*h*sizeof *backdrop); // optional cache
    W=w; H=h;
    scale=fmin(w/1600.,h/900.);
    ox=(int)round((W-scale*1600)/2);
    oy=(int)round((H-scale*900)/2);
    return true;
}
static int px(double x) {return ox+(int)round(x*scale);}
static int py(double y) {return oy+(int)round(y*scale);}
static C mix(C a,C b,int k) {
    if(k<=0) return a;
    if(k>=255) return b;
    C m=0xff00ff;
    return (((a&m)*(256-k)+(b&m)*k)>>8&m) |
           (((a&0xff00)*(256-k)+(b&0xff00)*k)>>8&0xff00);
}
static void dot(int x,int y,C color,int alpha) {
    if((unsigned)x<(unsigned)W && (unsigned)y<(unsigned)H) {
        C *dst=pixels+y*W+x;
        *dst=mix(*dst,color,alpha);
    }
}
static void box(int x,int y,int w,int h,int r,C c) {
    int l=px(x),t=py(y),right=px(x+w),bottom=py(y+h);
    if(right<=l) right=l+1;
    if(bottom<=t) bottom=t+1;
    double radius=fmin(r*scale,fmin(right-l,bottom-t)*.5);
    for(int j=t;j<bottom;j++) {
        if((unsigned)j>=(unsigned)H) continue;
        double dy=fmax(0,radius-fmin(j+.5-t,bottom-j-.5));
        int lo=l<0?0:l,hi=right>W?W:right;
        for(int i=lo;i<hi;i++) {
            if(dy>0 && (i+.5-l<radius || right-i-.5<radius)) {
                double dx=radius-fmin(i+.5-l,right-i-.5);
                dot(i,j,c,(int)((radius+.5-sqrt(dx*dx+dy*dy))*255));
            } else pixels[j*W+i]=c;
        }
    }
}
static void circ(int x,int y,int r,C c) {box(x-r,y-r,2*r,2*r,r,c);}
static void line(int x,int y,int X,int Y,int w,C c) {
    double a=px(x),b=py(y),dx=px(X)-a,dy=py(Y)-b,r=w*scale;
    double len=dx*dx+dy*dy;
    for(int j=(int)floor(b+fmin(0,dy)-r-1);j<=b+fmax(0,dy)+r+1;j++)
        for(int i=(int)floor(a+fmin(0,dx)-r-1);i<=a+fmax(0,dx)+r+1;i++) {
            double u=i+.5-a,v=j+.5-b;
            double t=len?fmin(1,fmax(0,(u*dx+v*dy)/len)):0;
            u-=t*dx;v-=t*dy;
            dot(i,j,c,(int)((r+.5-sqrt(u*u+v*v))*255));
        }
}

static int glyph_id(unsigned char c) {return (c<32 || c>126?'?':c)-32;}
static const struct Outline *outline(int face,int id) {
    return &outlines[face!=0 && face!=2][id];
}
static double advance(int face,int id) {
    const struct Outline *g=outline(face,id);
    return (double)sizes[face]*g->advance/g->em;
}
static int width(int face,const char *s) {
    double n=0;
    for(;*s;s++) n+=advance(face,glyph_id(*s));
    return (int)ceil(n);
}
typedef struct {double x; int direction;} Crossing;
static int compare_x(const void *p,const void *q) {
    double a=((const Crossing*)p)->x,b=((const Crossing*)q)->x;
    return (a>b)-(a<b);
}
/* Nonzero winding. Integrate exact horizontal coverage at eight subpixel
   scanlines. The immutable masks are reused until the drawable changes. */
static void rasterize(Glyph *g,const struct Outline *o,int size) {
    if(!o->count) return;
    double k=scale*size/o->em;
    double l=0,r=0,t=0,b=0;
    for(int i=0;i<o->count;i++) {
        const struct Edge *e=edges+o->first+i;
        l=fmin(l,fmin(e->x,e->u)); r=fmax(r,fmax(e->x,e->u));
        t=fmin(t,fmin(e->y,e->v)); b=fmax(b,fmax(e->y,e->v));
    }
    g->x=(int)floor(l*k); g->y=(int)floor(t*k);
    g->w=(int)ceil(r*k)-g->x; g->h=(int)ceil(b*k)-g->y;
    if(g->w<=0 || g->h<=0) return;
    double *row=calloc((size_t)g->w,sizeof *row);
    if(!row) return;
    g->mask=malloc((size_t)g->w*g->h);
    if(!g->mask) {free(row);return;}
    Crossing hits[NB_MAX_EDGES];
    for(int j=0;j<g->h;j++) {
        memset(row,0,(size_t)g->w*sizeof *row);
        for(int sample=0;sample<8;sample++) {
            double y=(g->y+j+(sample+.5)/8)/k;
            int n=0;
            for(int i=0;i<o->count;i++) {
                const struct Edge *e=edges+o->first+i;
                if((y<e->y)==(y<e->v)) continue;
                double x=e->x+(e->u-e->x)*(y-e->y)/(e->v-e->y);
                hits[n++]=(Crossing){x*k-g->x,e->v>e->y?1:-1};
            }
            qsort(hits,(size_t)n,sizeof *hits,compare_x);
            int winding=0;
            for(int i=0;i+1<n;i++) {
                winding+=hits[i].direction;
                if(!winding) continue;
                double a=fmax(0,hits[i].x),z=fmin(g->w,hits[i+1].x);
                for(int p=(int)a;p<z;p++) row[p]+=fmin(p+1,z)-fmax(p,a);
            }
        }
        for(int i=0;i<g->w;i++) g->mask[j*g->w+i]=(unsigned char)fmin(255,row[i]*255/8+.5);
    }
    free(row);
}
static void txt(int x,int y,int face,C color,const char *s) {
    double cursor=x;
    for(;*s;s++) {
        int id=glyph_id(*s);
        Glyph *g=&cache[face][id];
        if(!g->mask) rasterize(g,outline(face,id),sizes[face]);
        int left=px(cursor)+g->x,top=py(y)+g->y;
        if(g->mask) for(int j=0;j<g->h;j++) for(int i=0;i<g->w;i++) {
            int value=g->mask[j*g->w+i];
            if(value) dot(left+i,top+j,color,value);
        }
        cursor+=advance(face,id);
    }
}
static void fmt(int x,int y,int face,C color,const char *format,...) {
    char text[1024];va_list ap;
    va_start(ap,format);vsnprintf(text,sizeof text,format,ap);va_end(ap);
    txt(x,y,face,color,text);
}
static void mid(int x,int y,int face,C color,const char *s) {txt(x-width(face,s)/2,y,face,color,s);}
static void right(int x,int y,int face,C color,const char *s) {txt(x-width(face,s),y,face,color,s);}
static void fit(int x,int y,int face,C color,const char *s,int max) {
    if(width(face,s)<=max){txt(x,y,face,color,s);return;}
    char t[520];snprintf(t,sizeof t,"%.510s",s);
    size_t i=strlen(t);
    while(i && width(face,t)>max-26)t[--i]=0;
    strcat(t,"...");txt(x,y,face,color,t);
}
static void panel(int x,int y,int w,int h,int r,C fill,C edge) {
    box(x,y,w,h,r,edge);box(x+1,y+1,w-2,h-2,r-1,fill);
}
static void focus(int x,int y,int w,int h) {
    box(x-3,y-3,w+6,h+6,15,FG);box(x,y,w,h,12,0x203951);
}
static void check(int x,int y,int s,C c) {
    line(x-s,y,x-s/4,y+s*2/3,s/5+1,c);line(x-s/4,y+s*2/3,x+s,y-s*2/3,s/5+1,c);
}
static void shield(int x,int y,int s) {
    double size=s*scale;
    for(int j=-(int)size;j<=size;j++) {
        double v=j/size;
        double a=v<-.72?(v+1)*2.75:v<.06?.77:.77*sqrt(fmax(0,1-pow((v-.06)/.94,1.35)));
        if(v>.06) a*=1-.48*(v-.06);
        for(int i=-(int)(a*size)-1;i<=a*size+1;i++) {
            double q=abs(i)/size;
            double dist=fmin(a-q,fmin(v+1-q/2.75,1-v));
            C col=mix(0x56fdd1,0x247bea,(int)((v+1)*122));
            if(dist<.036) col=mix(col,0xe3fffb,i<0?175:110);
            else if(dist<.092) col=mix(col,0x123363,145);
            else if(dist<.105) col=mix(col,0x9affef,165);
            else {
                col=mix(col,0x03234d,(int)(104+(i>0?51:8)+q*30));
                if(v<-.28 && i<0) col=mix(col,0x81ffea,40);
            }
            dot(px(x)+i,py(y)+j,col,(int)(248*fmin(1,.5+dist*size)));
        }
    }
    check(x,y-s/15,s*34/100,0xf2ffff);
}
static void banner(void) {
    box(68,126,1464,274,26,0x28475b);
    for(int j=py(127);j<py(399);j++) for(int i=px(69);i<px(1531);i++) {
        double x=(i+.5-ox)/scale,y=(j+.5-oy)/scale;
        double dx=fmax(0,fabs(x-800)-706),dy=fmax(0,fabs(y-263)-111);
        double coverage=fmin(1,.5+scale*(25-sqrt(dx*dx+dy*dy)));
        if(coverage<=0) continue;
        double u=(x-1220.)/410.,v=(y-246.)/216.;
        C c=mix(0x102638,0x0c244e,(int)((x-69)*255/1461));
        c=mix(c,0x0f807d,(int)(135*exp(-u*u*1.7-v*v)));
        c=mix(c,0x29b5d9,(int)(90*exp(-u*u*9-v*v*3)));
        dot(i,j,c,(int)(coverage*255));
    }
    for(int j=0;j<62;j++) {
        double t=j/61.;
        for(int i=px(620);i<px(1530);i++) {
            double a=((i-ox)/scale-620)/910;
            double y=274+(t-.5)*122+49*sin(9*a+2.7*t)-64*sin(4*a-4*t+.45)+23*sin(12*a+t);
            if(y<129 || y>395)continue;
            double fade=fmin(1,a*3.4)*fmin(1,(y-129.)/30)*fmin(1,(395.-y)/40);
            double alpha=fade*(50+85*(1-t)*(1-t)),cy=oy+y*scale;
            C color=mix(0x53ffdb,0x5192ff,(int)(t*240));
            for(int k=(int)(cy-scale);k<=cy+scale;k++)
                dot(i,k,color,(int)(alpha*fmax(0,1-fabs(k-cy)/fmax(1,scale))));
        }
    }
    unsigned z=423;
    for(int j=0;j<150;j++){
        z=z*1664525u+1013904223u;int x=818+(int)(z%680);
        z=z*1664525u+1013904223u;int y=148+(int)(z%226);
        dot(px(x),py(y),0xa6fff4,95);
        if(j%8==0){dot(px(x)+1,py(y),0xa6fff4,130);dot(px(x),py(y)+1,0xa6fff4,140);}
    }
}
static void background(bool overview) {
    size_t bytes=(size_t)W*H*sizeof *pixels;
    if(backdrop && cached==(int)overview) {memcpy(pixels,backdrop,bytes);return;}
    for(int y=0;y<H;y++) {
        double v=((y-oy)/scale-100)/530;
        for(int x=0;x<W;x++) {
            double t=((x-ox)/scale-1300)/800;
            pixels[y*W+x]=mix(0x080f1c,0x142945,(int)(138*exp(-t*t-v*v)));
        }
    }
    if(overview) banner();
    if(backdrop) {memcpy(backdrop,pixels,bytes);cached=overview;}
}
static void logo(void) {
    for(int i=0;i<3;i++) {
        int x=74+i*14;
        line(x,77-i*4,x+10,52-i*4,5,i==2?BLUE:GREEN);
    }
    txt(135,76,5,FG,"netBlocker");
}
/* Prompts are drawn in logical coordinates, just like the rest of the UI.
   Use input IDs for buttons and separate symbols for paired directions. */
enum { PAD_ALL = OPTIONS+1, PAD_LR, PAD_UD, BUMPERS, PS_BUTTON };
typedef struct { int key; const char *label; } Prompt;
static int cap_width(int key) {
    return key==BUMPERS?114:key==PREV || key==NEXT?54:42;
}
static void keycap(int x,int y,int key) {
    if(key==BUMPERS) {
        keycap(x,y,PREV);
        keycap(x+60,y,NEXT);
        return;
    }
    const C fill=0x14273e,edge=0x506782;
    int w=cap_width(key);
    panel(x,y-19,w,38,10,fill,edge);
    x+=w/2;
    switch(key) {
    case ACCEPT:
        line(x-8,y-8,x+8,y+8,2,BLUE);
        line(x+8,y-8,x-8,y+8,2,BLUE);
        break;
    case BACK:
        circ(x,y,11,CORAL);
        circ(x,y,8,fill);
        break;
    case SQUARE:
        box(x-10,y-10,20,20,3,0xffabe1);
        box(x-7,y-7,14,14,1,fill);
        break;
    case TRIANGLE:
        line(x,y-10,x-10,y+8,2,GREEN);
        line(x,y-10,x+10,y+8,2,GREEN);
        line(x-10,y+8,x+10,y+8,2,GREEN);
        break;
    case OPTIONS:
        for(int i=-1;i<=1;i++) box(x-11,y+7*i-2,22,4,2,FG);
        break;
    case LEFT:
        line(x-8,y,x+1,y+8,2,FG);
        line(x-8,y,x+1,y-8,2,FG);
        break;
    case PAD_LR:
    case PAD_UD:
        for(int s=-1;s<=1;s+=2) for(int d=-1;d<=1;d+=2) {
            if(key==PAD_LR) line(x+s*11,y,x+s*4,y+d*7,2,FG);
            else line(x,y+s*11,x+d*7,y+s*4,2,FG);
        }
        break;
    case PAD_ALL:
        box(x-4,y-12,8,24,2,FG);
        box(x-12,y-4,24,8,2,FG);
        circ(x,y,2,fill);
        break;
    case PREV: case NEXT: case PS_BUTTON:
        mid(x,y+6,1,FG,key==PREV?"L1":key==NEXT?"R1":"PS");
        break;
    }
}
static int prompt_width(int key,const char *label) {
    return cap_width(key)+(*label?12+width(2,label):0);
}
static int prompt(int x,int y,int key,const char *label) {
    keycap(x,y,key);
    if(*label) txt(x+cap_width(key)+12,y+7,2,FG,label);
    return x+prompt_width(key,label)+32;
}
static void prompt_right(int end,int y,int key,const char *label) {
    prompt(end-prompt_width(key,label),y,key,label);
}
/* A zero key hides a contextual action without leaving a gap. */
static void prompt_group(int center,int y,const Prompt *items,size_t count) {
    int w=0;
    for(size_t i=0;i<count;i++) if(items[i].key)
        w+=prompt_width(items[i].key,items[i].label)+(w?32:0);
    int x=center-w/2;
    for(size_t i=0;i<count;i++) if(items[i].key)
        x=prompt(x,y,items[i].key,items[i].label);
}
#define PROMPTS(cx,cy,...) prompt_group(cx,cy,(const Prompt[]){__VA_ARGS__}, \
    sizeof((const Prompt[]){__VA_ARGS__})/sizeof(Prompt))
static int hint(int x,int key,const char *label) {
    return prompt(x,840,key,label);
}
static void header(const nb_view_state *u) {
    logo();
    const char *names[]={"Overview","Rules","Blocklists","Activity","Games"};
    int centers[]={535,672,815,966,1102};
    for(int i=0;i<TAB_COUNT;i++) {
        mid(centers[i],73,3,i==u->tab?FG:MUTED,names[i]);
        if(i==u->tab)box(centers[i]-24,91,48,4,2,GREEN);
    }
    keycap(400,63,PREV);
    keycap(1190,63,NEXT);
    bool bad=u->damaged || u->live.errors;
    bool pending=u->live.revision!=u->cfg.revision;
    bool limited=dns_limited(&u->live);
    bool offline=u->live.dns4_error && u->live.dns6_error;
    C dotc=bad || offline?CORAL:limited || pending?AMBER:GREEN;
    const char *label=bad?"Config error":offline?"DNS offline":limited?"DNS limited":pending?"Applying":"Listeners ready";
    int x=1522-width(2,label);
    circ(x-23,64,12,mix(0x12213a,dotc,45));circ(x-23,64,6,dotc);
    txt(x,72,2,FG,label);
}
static void button(int x,int y,int w,const char *s,bool selected,bool on) {
    if(selected) focus(x,y,w,54);
    else box(x,y,w,54,12,0x20354a);
    if(on) box(x+3,y+3,w-6,48,10,GREEN);
    else if(selected) box(x+3,y+3,w-6,48,10,0x2a4660);
    mid(x+w/2,y+35,3,on?DARK:FG,s);
}
/* Position and the mark inside the thumb both convey the state. */
static void switch_control(int x,int y,bool on,bool active) {
    C track=active?(on?GREEN:0x526984):0x34445b;
    C knob=active?(on?DARK:FG):MUTED;
    int center=x+(on?14:-14);
    box(x-31,y-17,62,34,17,track);
    circ(center,y,13,knob);
    if(on) check(center,y,6,active?GREEN:PANEL);
    else box(center-6,y-1,12,3,1,track);
}
static void toggle(int x,int y,bool on) {
    switch_control(x,y,on,true);
}
static void badge(int x,int y,int reason) {
    bool blocked=reason>=PERSONAL && reason<FAILED;
    C fg=reason==ROUTED?BLUE:reason==FAILED?AMBER:blocked?CORAL:GREEN;
    box(x-108,y-17,108,34,10,mix(PANEL,fg,26));
    mid(x-54,y+6,1,fg,reason==ROUTED?"Redirect":reason==FAILED?"Error":blocked?"Blocked":"Allowed");
}
static void eventrow(const Event *e,int x,int y,int w,bool detail) {
    C col=e->reason==ROUTED?BLUE:e->reason==FAILED?AMBER:e->reason>=PERSONAL?CORAL:GREEN;
    circ(x+6,y,5,col);
    fit(x+29,y+7,2,FG,e->domain,detail?785:w-166);
    if(detail) {
        const char *type=e->type==1?"A":e->type==28?"AAAA":e->type==65?"HTTPS":"Other";
        txt(x+834,y+7,2,MUTED,type);
        txt(x+952,y+7,2,MUTED,e->temporary?"Timed allow":reasons[e->reason]);
        time_t t=e->when;struct tm *tm=localtime(&t);
        if(tm) fmt(x+1133,y+7,2,MUTED,"%02d:%02d:%02d",tm->tm_hour,tm->tm_min,tm->tm_sec);
    }
    badge(x+w,y,(int)e->reason);
}
static void icon(int x,int y,int item) {
    C c=item==0?BLUE:item==1?0xc1acff:item==2?GREEN:AMBER;
    box(x-21,y-21,42,42,12,mix(PANEL,c,29));
    if(item==0) {
        line(x,y-11,x,y+5,2,c);line(x-7,y-2,x,y+5,2,c);line(x+7,y-2,x,y+5,2,c);
        box(x-10,y+10,20,3,1,c);
    } else if(item==1) {
        for(int i=0;i<3;i++) box(x-10+i*8,y-(i==1?11:5),4,i==1?22:12,2,c);
    } else if(item==2) {
        line(x,y-8,x-9,y+8,1,c);line(x,y-8,x+9,y+8,1,c);line(x-9,y+8,x+9,y+8,1,c);
        circ(x,y-8,4,c);circ(x-9,y+8,4,c);circ(x+9,y+8,4,c);
    } else for(int i=-1;i<2;i+=2) {
        box(x-11,y+7*i-5,22,10,3,c);circ(x-6,y+7*i,2,PANEL);
    }
}
static void home(const nb_view_state *u) {
    const char *title[]={"Filtering active","All DNS blocked","Filtering paused"};
    const char *desc[]={"Personal rules, presets and enabled lists apply.","Every new DNS lookup is denied, including allow rules.","All valid lookups go to your upstream resolver."};
    unsigned m=u->live.mode;
    bool err=u->damaged||u->live.errors;
    bool empty=m==FILTER && !u->cfg.presets && !u->live.active;
    for(unsigned i=0;empty && i<u->cfg.nr;i++) if(!u->cfg.rules[i].allow) empty=false;
    bool limited=dns_limited(&u->live);
    bool offline=u->live.dns4_error && u->live.dns6_error;
    C accent=err || offline?CORAL:limited || empty?AMBER:m==FILTER?GREEN:m==LOCK?BLUE:AMBER;
    if(limited) {
        txt(112,178,1,accent,"AUTOMATIC RECOVERY");
        txt(109,242,6,FG,offline?"DNS offline":u->live.dns4_error?"IPv6 only":"IPv4 only");
        txt(112,283,2,0xb6c9df,offline?"Rules are saved. No DNS requests reach netBlocker.":"One listener is unavailable. Retrying automatically.");
    } else if(u->live.session) {
        char label[110];
        snprintf(label,sizeof label,"CONSOLE DNS   /   %s   /   %s",u->live.label,u->live.manual?"TIMER":"TITLE");
        fit(112,178,1,accent,label,755);
        empty=false;
    } else txt(112,178,1,accent,"DNS PROTECTION");
    if(!limited) {
        txt(109,242,6,FG,err?"Check configuration":empty?"No blocking rules":u->live.session?"DNS session active":title[m]);
        txt(112,283,2,0xb6c9df,err?"Check policy.txt and cached lists before relying on DNS.":empty?"Enable a preset or add a block rule to start filtering.":u->live.session?"Profile rules apply to the entire console.":desc[m]);
    }
    for(int i=0;i<3;i++)button(113+186*i,315,169,modes[i],!u->row && u->col==i,(unsigned)i==u->cfg.mode);
    if(!limited && !err && !empty && m==FILTER)shield(1218,263,104);
    else {
        circ(1218,263,80,0x103450);
        circ(1218,263,71,accent);circ(1218,263,66,0x103450);
        if(limited) {box(1212,224,12,53,6,accent);circ(1218,294,7,accent);}
        else if(m==OPEN && !err) {box(1193,231,16,64,6,accent);box(1227,231,16,64,6,accent);}
        else line(1189,263,1247,263,6,accent);
    }
    panel(68,427,650,350,23,PANEL,EDGE);
    panel(742,427,790,350,23,PANEL,EDGE);
    txt(102,481,4,FG,"Quick controls");
    if(offline || u->cfg.mode!=FILTER)right(680,480,0,AMBER,"Presets inactive");
    txt(777,481,4,FG,"Recent activity");
    char counts[120];
    snprintf(counts,sizeof counts,"%u blocked   /   %u queries",u->live.blocked,u->live.count);
    right(1497,480,1,MUTED,counts);
    for(int i=0;i<4;i++) {
        int y=531+i*64;
        if(i)box(104,y-32,576,1,0,EDGE);
        if(u->row==i+1)focus(88,y-29,610,58);
        icon(125,y,i);
        txt(168,y+8,2,FG,i<3?presets[i]:"Upstream DNS");
        if(i<3)toggle(648,y,(u->cfg.presets&(1u<<i))!=0);
        else right(675,y+8,3,BLUE,*u->cfg.routes.custom?"Custom":addresses[u->cfg.resolver]);
    }
    if(u->live.used) {
        for(unsigned i=0;i<u->live.used && i<4;i++) {
            int y=531+(int)i*64;
            if(i)box(778,y-32,718,1,0,EDGE);
            eventrow(u->live.events+i,778,y,718,false);
        }
    } else {
        for(int i=-3;i<=3;i++) {
            int h=12+9*((i*i+3)%5);
            box(1134+i*12,586-h/2,6,h,3,i==0?GREEN:0x407281);
        }
        mid(1137,653,3,FG,offline?"No active DNS listener":"Waiting for client queries");
        if(offline) PROMPTS(1137,685,{TRIANGLE,"DNS details"});
        else mid(1137,691,2,MUTED,"Check your console DNS settings if this stays empty.");
    }
}
static const char *description(unsigned mode) {
    switch(mode) {
    case DENY_LIST:return "Deny listed domains and their subdomains.";
    case ONLY_LIST:return "Deny every domain outside the selected lists.";
    case DENY_DNS:return "Deny every supported DNS lookup on this console.";
    default:return "Use the normal console rules with no extra blocks.";
    }
}
static void profiles_view(const nb_view_state *u) {

    txt(70,196,6,FG,"Games & apps");
    txt(72,242,2,MUTED,"Totals are saved by title ID. Lookups include background activity while the game is in focus.");
    const char *state=!u->live.detector?"Detection idle":
        u->live.detector==1?"Waiting for detector":u->live.foreground[0]?u->live.foreground:"No title in focus";
    char playing[80];
    if(*u->live.foreground) {
        const char *name=game_label(&u->cfg,u->live.foreground);
        snprintf(playing,sizeof playing,"Now playing   /   %.28s",name);
        state=playing;
    }
    right(1525,186,3,u->live.detector==1?AMBER:BLUE,state);
    panel(68,283,520,495,22,PANEL,EDGE);
    panel(612,283,920,495,22,PANEL,EDGE);
    button(94,310,468,"Browse apps and games",!u->row,false);
    unsigned start=u->row>5?(unsigned)u->row-5:0;
    for(unsigned i=start;i<u->cfg.np && i<start+5;i++) {
        const Profile *a=u->cfg.profiles+i;
        int y=415+73*(int)(i-start);
        bool active=u->cfg.revision==u->live.revision && u->live.session==i+1;
        if((int)i+1==u->row)focus(95,y-30,466,60);
        box(113,y-20,40,40,11,active?0x185448:0x263953);
        char initial[]={(char)toupper((unsigned char)a->name[0]),0};
        mid(133,y+8,3,active?GREEN:BLUE,initial);
        fit(176,y+8,3,FG,a->name,300);
        if(active)circ(524,y,7,GREEN);
    }
    if(!u->row) {
        txt(662,363,5,FG,"Choose an app or game");
        txt(662,433,2,MUTED,"1.  Pick a tile to fill in the name and title ID.");
        txt(662,493,2,MUTED,"2.  Choose a DNS policy.");
        prompt(975,486,OPTIONS,"Save profile");
        txt(662,553,2,MUTED,"3.  Open the game to activate its profile in Filter mode.");
        txt(662,669,3,AMBER,"Scope");
        txt(662,714,2,MUTED,"Profiles cannot isolate connections or control inbound traffic.");
        return;
    }
    const Profile *a=&u->cfg.profiles[u->row-1];
    bool active=u->cfg.revision==u->live.revision && u->live.session==(unsigned)u->row;
    fit(655,353,5,FG,a->name,515);
    right(1485,350,1,active?GREEN:MUTED,active?(u->live.manual?"ACTIVE   /   TIMER":"ACTIVE   /   TITLE"):"SAVED");
    box(654,383,832,1,0,EDGE);
    txt(655,432,1,DIM,"DNS POLICY");
    txt(655,480,4,GREEN,session_modes[a->mode]);
    txt(655,518,2,MUTED,description(a->mode));
    txt(1172,432,1,DIM,"AUTOMATIC TRIGGER");
    txt(1172,480,4,FG,a->title[0]?a->title:"Manual only");
    box(654,553,832,1,0,EDGE);
    if(*a->title) {
        if(u->cfg.revision!=u->live.revision) {
            txt(655,645,2,MUTED,"Waiting for the service to apply changes");return;
        }
        const GameTotals *g=&u->live.games[u->row-1];
        const char *labels[]={"IN FOCUS","LOOKUPS","BLOCKED","REDIRECTS"};
        for(int i=0;i<4;i++) txt(655+208*i,608,1,DIM,labels[i]);
        fmt(655,660,3,FG,"%uh %02um %02us",g->seconds/3600,g->seconds/60%60,g->seconds%60);
        fmt(863,660,4,FG,"%u",g->queries);
        fmt(1071,660,4,AMBER,"%u",g->denied);
        fmt(1279,660,4,GREEN,"%u",g->routed);
        box(654,691,832,1,0,EDGE);
        txt(655,739,2,BLUE,"D-pad right    /    Game diagnostics");
        prompt(1230,731,ACCEPT,"Edit profile");
        return;
    }
    txt(655,600,1,DIM,"SELECTED LISTS");
    int n=0;
    for(unsigned i=0;i<u->cfg.nl;i++) if(a->mask&(1u<<i)) {
        if(n<2) {
            const List *l=u->cfg.lists+i;
            int y=649+n*48;
            txt(655,y,1,l->remote?BLUE:GREEN,l->remote?"HTTPS":"FILE");
            fit(750,y,2,FG,l->source,525);
            char size[48];snprintf(size,sizeof size,"%u entries",l->count);
            right(1483,y,2,MUTED,size);
        }
        n++;
    }
    if(!n)txt(655,652,2,MUTED,"No lists assigned");
    if(n>2)fmt(655,743,0,DIM,"+ %d more",n-2);
    if(n && (a->mode==STANDARD || a->mode==DENY_DNS))right(1485,743,0,AMBER,"Lists inactive in this mode");
}
static void profile_editor(const nb_view_state *u) {
    panel(204,62,1192,774,26,PANEL,0x43627b);
    txt(258,129,5,FG,u->row?"Edit profile":"New profile");
    right(1343,125,1,AMBER,"CONSOLE-WIDE DNS");
    txt(259,177,2,MUTED,description(u->draft.mode));
    const char *keys[]={"Name","DNS policy","Automatic title ID"};
    for(int i=0;i<3;i++) {
        int y=235+65*i;
        if(u->edit_row==i)focus(254,y-27,1092,54);
        txt(276,y+8,2,MUTED,keys[i]);
        if(i==0)fit(651,y+8,3,FG,u->draft.name,650);
        if(i==1)fmt(651,y+8,3,GREEN,"<    %s    >",session_modes[u->draft.mode]);
        if(i==2)txt(651,y+8,3,FG,*u->draft.title?u->draft.title:"Manual only");
    }
    txt(259,432,1,DIM,"ATTACHED LISTS");
    right(1342,432,0,MUTED,"Global lists always apply");
    int start=u->edit_row>5?u->edit_row-5:0;
    if(start+3>(int)u->cfg.nl)start=u->cfg.nl>3?(int)u->cfg.nl-3:0;
    if(!u->cfg.nl)txt(274,506,2,MUTED,"Import a file under Blocklists first.");
    for(int j=0;j<3 && j+start<(int)u->cfg.nl;j++) {
        int i=j+start,y=482+59*j;
        const List *l=u->cfg.lists+i;
        if(u->edit_row==i+3)focus(254,y-25,1092,51);
        fit(275,y+8,2,FG,l->source,748);
        txt(1057,y+6,1,l->enabled?AMBER:MUTED,l->enabled?"Global":"Profile only");
        toggle(1288,y,!!(u->draft.mask&(1u<<i)));
    }
    button(258,663,1084,"Save profile",u->edit_row==(int)u->cfg.nl+3,true);
    bool title=u->edit_row==2,save=u->edit_row==(int)u->cfg.nl+3;
    const char *action=u->edit_row==0?"Edit name":title?"Choose app":
        u->edit_row==1?"Next policy":save?"Save":"Toggle list";
    PROMPTS(800,750,{ACCEPT,action},{u->edit_row==1?PAD_LR:NONE,"Change policy"},
        {title && *u->draft.title?SQUARE:NONE,"Clear ID"},{save?NONE:OPTIONS,"Save"},{BACK,"Cancel"});
    mid(800,796,0,MUTED,*u->draft.title?
        "Filter mode applies this profile while the game is in front.":
        "Choose an app for automatic switching or use a manual timer.");
}

static void directory_view(const nb_view_state *u) {
    bool rules=u->tab==RULES,log=u->tab==LOG;
    unsigned n=log?u->live.used:rules?u->cfg.nr:u->cfg.nl;

    txt(70,196,6,FG,rules?"Personal rules":log?"DNS activity":"Blocklists");
    if(log) {
        char summary[440];
        snprintf(summary,sizeof summary,"%s    /    %u %s%s%s",
            u->tools.suggestions?"Review 3+ blocks per host and game":"Live history    /    Last 96 requests",
            n,u->tools.suggestions?"suggestions":"matches",*u->tools.search?"    /    Filter    ":"",u->tools.search);
        fit(72,242,2,MUTED,summary,1430);
    } else txt(72,242,2,MUTED,rules?"Applies to a domain and its subdomains. The most specific personal rule wins.":
        u->private_import?"New lists apply only to profiles you choose. Row switches control global blocking.":
        "New lists apply to all apps. Turn off Global import to attach new lists to profiles only.");
    if(u->tab==LISTS) {
        button(800,151,214,"Import .txt",!u->row && !u->col,false);
        button(1032,151,228,"+  HTTPS URL",!u->row && u->col==1,false);
        if(!u->row && u->col==2) focus(1278,151,247,54);
        else box(1278,151,247,54,12,0x20354a);
        txt(1294,185,2,FG,"Global import");
        toggle(1477,178,!u->private_import);
    } else if(log) {
        box(795,151,349,54,12,u->tools.suggestions?0x185147:0x20354a);
        PROMPTS(969,178,{TRIANGLE,u->tools.suggestions?"Live activity":"Suggestions"});
        box(1160,151,365,54,12,0x20354a);
        PROMPTS(1342,178,{OPTIONS,"Game diagnostics"});
    } else {
        button(805,151,200,"+  Block",!u->row && !u->col,false);
        button(1026,151,200,"+  Allow",!u->row && u->col==1,false);
        button(1247,151,278,"Redirects",!u->row && u->col==2,false);
    }
    panel(68,283,1464,495,22,PANEL,EDGE);
    txt(107,331,1,DIM,log?"DOMAIN":rules?"DOMAIN AND SUBDOMAINS":"SOURCE");
    if(log && u->tools.suggestions) {
        txt(860,331,1,DIM,"GAME IN FOCUS");txt(1115,331,1,DIM,"REASON");right(1490,331,1,DIM,"BLOCKS");
    } else if(log) {
        txt(941,331,1,DIM,"TYPE");txt(1059,331,1,DIM,"REASON");txt(1240,331,1,DIM,"TIME");
        right(1490,331,1,DIM,"RESULT");
    } else {
        char label[80];snprintf(label,sizeof label,"%u / %d",n,rules?MAX_PERSONAL:MAX_LISTS);
        txt(rules?431:231,331,1,MUTED,label);
        if(rules) mid(1348,331,1,DIM,"ACTION");
        else {
            txt(1136,331,1,DIM,"SIZE");
            mid(1435,331,1,DIM,"GLOBAL");
        }
    }
    box(104,353,1392,1,0,EDGE);
    if(!n) {
        mid(800,531,5,FG,rules?"No personal rules":log?u->tools.suggestions?"No repeated blocks":*u->tools.search?"No matching lookups":"No queries yet":"No imported lists");
        mid(800,582,2,MUTED,rules?"Add a domain above or choose one from Activity.":log?u->tools.suggestions?"Play a saved game with automatic detection active.":*u->tools.search?"Clear the filter or wait for new traffic.":"Use the local DNS service to see lookups here.":
            "Use a direct HTTPS link or place a file in " INBOX);
        return;
    }
    int idx=log?u->row:u->row-1;
    int start=idx>=6?idx-5:0;
    for(int j=0;j<6 && start+j<(int)n;j++) {
        int i=j+start,y=392+67*j;
        if(i==idx)focus(92,y-28,1410,56);
        if(log && u->tools.suggestions) {
            const Event *e=&u->live.events[i];
            circ(114,y,5,AMBER);
            fit(136,y+7,2,FG,e->domain,672);
            fit(860,y+7,2,BLUE,game_label(&u->cfg,e->game),233);
            txt(1115,y+7,2,MUTED,reasons[e->reason]);
            char total[20];snprintf(total,sizeof total,"%u",e->hits);right(1490,y+7,3,AMBER,total);
        } else if(log)eventrow(&u->live.events[i],107,y,1385,true);
        else if(rules) {
            const Rule *r=u->cfg.rules+i;
            fit(115,y+8,2,FG,r->domain,1070);
            box(1228,y-21,240,42,12,0x081323);
            box(r->allow?1348:1231,y-18,117,36,9,r->allow?GREEN:CORAL);
            mid(1289,y+7,1,r->allow?MUTED:DARK,"Block");
            mid(1406,y+7,1,r->allow?DARK:MUTED,"Allow");
        } else {
            const List *l=u->cfg.lists+i;
            txt(115,y+8,1,l->remote?BLUE:GREEN,l->remote?"HTTPS":"FILE");
            fit(230,y+8,2,FG,l->source,850);
            fmt(1136,y+8,2,MUTED,"%u entries",l->count);
            toggle(1435,y,l->enabled);
        }
    }
    if(n>6) {
        box(1514,362,4,392,2,EDGE);
        box(1514,362+392*start/(int)n,4,392*6/(int)n,2,BLUE);
    }
}
static void update_panel(const nb_view_state *u) {
    const UpdateState *v=&u->updates;
    const char *names[]={"Check for updates","Automatic updates","Download and install","Restore previous version"};
    const char *values[]={v->busy?"Working":v->enabled?"GitHub":"Offline",NULL,
                          v->available?v->latest:"Unavailable",v->backup?v->previous:"No backup"};
    panel(283,108,1034,666,25,PANEL,0x43627b);
    txt(348,189,5,FG,"netBlocker updates");
    right(1250,187,1,v->pending?AMBER:GREEN,v->pending?"RESTART REQUIRED":v->enabled?"SIGNED RELEASES":"OFFLINE BUILD");
    txt(349,246,2,MUTED,"Running   " NB_VERSION);
    fmt(628,246,2,MUTED,"Latest   %s",*v->latest?v->latest:"Unchecked");
    char output[48];
    snprintf(output,sizeof output,"UI   %d x %d",W,H);
    right(1250,246,2,MUTED,output);
    box(348,278,904,1,0,EDGE);
    bool can_check=v->enabled && !v->busy && !v->pending;
    bool managed=can_check && v->managed;
    const bool actions[]={can_check,managed,managed && v->available,managed && v->backup};
    for(int i=0;i<4;i++) {
        int y=336+77*i;
        bool active=actions[i];
        if(u->update_row==i) focus(340,y-37,920,65);
        txt(374,y+4,3,active?FG:DIM,names[i]);
        if(i==1) switch_control(1194,y-4,v->automatic,active);
        else right(1225,y+4,2,active?GREEN:MUTED,values[i]);
    }
    box(348,614,904,1,0,EDGE);
    const char *note=*v->status?v->status:"Offline build. Online updates are disabled.";
    bool explain=can_check && (u->update_row==1 || !v->managed);
    fit(350,explain?649:665,2,BLUE,note,900);
    if(explain) {
        const char *hint=!v->managed?"Store install? Update the tile, rescan Media and load its matching ELF once.":
            v->automatic?"On   /   Signed updates install in the background. Restart to apply.":
                         "Off   /   Ask before installing. Turn on to install the latest release.";
        fit(350,682,1,MUTED,hint,900);
    }
    bool selectable=actions[u->update_row];
    PROMPTS(800,723,{PAD_UD,"Navigate"},{selectable?ACCEPT:NONE,u->update_row==1?"Toggle":"Select"},{BACK,"Back"});
}
static const char *listener_label(int error) {
    if(!error) return "Listening";
    if(error==EADDRINUSE) return "Port in use";
    if(error==EACCES || error==EPERM) return "Permission denied";
    if(error==EAFNOSUPPORT || error==EPROTONOSUPPORT) return "Unsupported";
    return "Unavailable";
}
static void recovery_panel(const nb_view_state *u) {
    int errors[]={u->live.dns4_error,u->live.dns6_error};
    bool busy=errors[0]==EADDRINUSE || errors[1]==EADDRINUSE;
    bool denied=errors[0]==EACCES || errors[0]==EPERM || errors[1]==EACCES || errors[1]==EPERM;
    panel(262,141,1076,618,26,PANEL,0x456482);
    txt(330,206,1,AMBER,"AUTOMATIC RECOVERY");
    right(1270,206,1,MUTED,"RETRYING EVERY 3 SECONDS");
    txt(328,274,5,FG,busy?"DNS port in use":denied?"DNS access denied":"Limited DNS availability");
    txt(330,323,2,MUTED,errors[0] && errors[1]?"netBlocker cannot filter DNS yet. You can still edit your rules.":
        "Only queries sent to the active listener can use your rules.");
    for(int i=0;i<2;i++) {
        int y=355+i*74;
        box(330,y,940,63,12,0x0b172a);
        C color=errors[i]?AMBER:GREEN;
        circ(361,y+31,6,color);
        txt(390,y+40,3,FG,i?"IPv6":"IPv4");
        fmt(530,y+39,2,MUTED,"%s   /   UDP %d",i?"::1":"127.0.0.1",DNS_PORT);
        right(1237,y+39,2,color,listener_label(errors[i]));
    }
    fit(330,552,2,MUTED,busy?"Check for duplicate launches or another DNS service. The port owner is unknown.":
        denied?"Check whether your loader allows the DNS port. See service.log for details.":
        "Check the network and service.log. netBlocker will keep trying in the background.",946);
    button(330,601,456,"Retry now",!u->continue_dns,false);
    button(814,601,456,"Continue to dashboard",u->continue_dns,false);
    PROMPTS(800,704,{PAD_LR,"Choose"},{ACCEPT,"Select"},{BACK,"Continue"});
}
static void network_tools(const nb_view_state *u) {
    const ToolPanel *p=&u->tools;
    unsigned sel=p->cursor;
    if(u->dialog==TOOL_CONFIRM) {
        bool clear=sel==CLEAR_TIMERS,save=sel==BACKUP_SETTINGS;
        panel(256,208,1088,475,24,PANEL,0x43627b);
        txt(316,282,1,AMBER,clear?"TEMPORARY ACCESS":"SETTINGS BACKUP");
        txt(316,351,5,FG,clear?"End all temporary exceptions?":save?"Save a local backup?":"Restore saved settings?");
        fit(317,416,2,FG,clear?"Your permanent rules will apply immediately.":save?
            "Replaces the previous backup. It contains private domains and list URLs.":
            "Replaces rules, lists, profiles, redirects, DNS and automatic update preferences.",963);
        fit(317,466,2,MUTED,clear?"Already cached answers may remain in use.":save?
            "Keep a copy off the console. Timers, logs and game totals are excluded.":
            "Only restore a trusted backup. It may enable automatic downloads.",960);
        if(!clear) txt(317,526,2,BLUE,ROOT "/settings.nbb");
        PROMPTS(800,613,{ACCEPT,clear?"End all":save?"Save backup":"Restore"},{BACK,"Cancel"});
        return;
    }
    const char *names[]={"DNS health check","HTTPS blocklist refresh","Profile activation alerts",
                         "End temporary exceptions","Back up settings","Restore settings"};
    const char *freq[]={"Off","Every 6 hours","Daily","Weekly"};
    char count[32];snprintf(count,sizeof count,"%u active",p->timers);
    const char *labels[]={"Run check",freq[u->cfg.refresh],"",count,"Export","Review"};
    panel(236,64,1128,774,26,PANEL,0x43627b);
    txt(301,144,5,FG,"Network tools");
    right(1296,142,1,dns_limited(&u->live)?AMBER:GREEN,dns_limited(&u->live)?"CHECK LISTENERS":"LISTENERS READY");
    box(300,178,1000,1,0,EDGE);
    for(unsigned i=0;i<TOOL_COUNT;i++) {
        int y=229+69*(int)i;
        if(i==sel) focus(291,y-32,1018,60);
        txt(320,y+7,3,FG,names[i]);
        if(i==PROFILE_ALERTS) toggle(1248,y,!u->cfg.quiet);
        else right(1275,y+7,2,i==CLEAR_TIMERS && !p->timers?DIM:GREEN,labels[i]);
    }
    box(300,626,1000,1,0,EDGE);
    const char *line[]={
        *p->health?p->health:"Query example.org using your configured resolver and time its response.",
        "Refresh all HTTPS lists, including lists used only by profiles.",
        "Show a console notification when a game activates a profile.",
        "Remove all timed exceptions. Permanent rules stay in place.",
        "Save policy, profiles, redirects, preferences and cached lists.",
        "Restore a trusted settings backup and replace the current configuration."
    };
    const char *detail[]={
        *p->filtering?p->filtering:"Checks a blocked name on local DNS when one is available.",
        !u->cfg.refresh?"Manual refresh only. Local files always require a manual refresh.":
            *p->schedule?p->schedule:"Checks run while the background service is running.",
        "Manual sessions and repeated checks do not trigger alerts.",
        "Use Activity to allow a single host for 5, 15 or 30 minutes.",
        ROOT "/settings.nbb", ROOT "/settings.nbb"
    };
    fit(304,678,2,BLUE,line[sel],993);
    fit(304,719,2,MUTED,detail[sel],993);
    PROMPTS(800,783,{PAD_UD,"Navigate"},{sel==REFRESH_LISTS?PAD_LR:NONE,"Schedule"},
        {ACCEPT,sel==PROFILE_ALERTS?"Toggle":sel==CHECK_DNS?"Run check":"Select"},{BACK,"Back"});
}
static void inspect_host(const nb_view_state *u) {
    static const char *lengths[]={"Allow 5 min","Allow 15 min","Allow 30 min","End timer"};
    const ToolPanel *p=&u->tools;
    panel(235,163,1130,568,24,PANEL,0x43627b);
    txt(294,234,1,GREEN,u->inspected.hits>=3?"REPEATED BLOCKS    /    REVIEW":"DNS ACTIVITY    /    REVIEW");
    if(p->remaining) {
        char left[50];snprintf(left,sizeof left,"Timer    %u:%02u",p->remaining/60,p->remaining%60);
        right(1300,234,2,AMBER,left);
    }
    fit(294,308,4,FG,u->inspected.domain,1000);
    if(*u->inspected.game) fmt(294,361,2,MUTED,"During %s    /    %u lookup%s    /    Includes background apps",
        u->inspected.game,u->inspected.hits,u->inspected.hits==1?"":"s");
    else txt(294,361,2,MUTED,"Changes apply to DNS requests from the whole console.");
    button(294,405,310,"Block",u->col==0,false);
    button(622,405,310,"Always allow",u->col==1,false);
    button(950,405,355,lengths[p->duration],u->col==2,false);
    fit(294,521,2,BLUE,u->col==2?"Temporary access covers this exact host. Active profile restrictions still apply.":
        "Permanent rules cover this domain and its subdomains.",1006);
    txt(294,562,2,MUTED,"A blocked lookup alone does not mean the game needs this domain.");
    PROMPTS(800,662,{PAD_LR,"Choose"},{TRIANGLE,"Duration"},{ACCEPT,"Apply"},{BACK,"Cancel"});
}
static void dialog(const nb_view_state *u) {
    for(int j=0;j<H;j++)for(int i=0;i<W;i++)dot(i,j,0x020712,197);
    if(u->dialog==TOOL_WORK) {
        panel(322,298,956,304,23,PANEL,0x43627b);
        mid(800,433,5,FG,u->tools.cursor==BACKUP_SETTINGS?"Saving backup":"Checking backup and restoring settings");
        mid(800,506,2,MUTED,"The DNS service is still running.");
        return;
    }
    if(u->dialog==TOOLS || u->dialog==TOOL_CONFIRM) {network_tools(u);return;}
    if(u->dialog==INSPECT) {inspect_host(u);return;}
    if(u->dialog==DNS_RECOVERY) {recovery_panel(u);return;}
    if(u->dialog==UPDATE_OFFER) {
        const UpdateState *v=&u->updates;
        panel(286,202,1028,496,24,PANEL,0x43627b);
        txt(344,270,1,GREEN,"SIGNED UPDATE AVAILABLE");
        fmt(344,342,5,FG,"netBlocker %s",v->latest);
        right(1252,338,2,MUTED,"Running   " NB_VERSION);
        box(344,375,912,1,0,EDGE);
        if(v->managed) {
            txt(344,427,2,FG,"Keep your rules and save a backup of the current version.");
            txt(344,467,2,MUTED,"DNS stays active. Restart the service when ready to apply the update.");
            button(344,512,444,"Update now",u->update_row==0,false);
            button(812,512,444,"Later",u->update_row==1,false);
            PROMPTS(800,638,{PAD_LR,"Choose"},{ACCEPT,"Select"},{BACK,"Later"});
        } else {
            txt(344,427,2,FG,"This copy is managed outside netBlocker.");
            txt(344,467,2,MUTED,"Update your loader ELF and any store dashboard together.");
            button(344,512,912,"Got it",true,false);
            PROMPTS(800,638,{ACCEPT,"Dismiss"},{BACK,"Back"});
        }
        return;
    }
    if(u->dialog==UPDATE_PANEL) {update_panel(u);return;}
    if(u->dialog==EDIT_PROFILE) {profile_editor(u);return;}
    if(u->dialog==TYPING) {
        if(u->action>=ROUTE_HOST) {
            const char *names[]={"Hostname","IPv4 destination","IPv6 destination","Foreground title ID","Rule name","Custom upstream DNS"};
            const char *tips[]={"Enter the hostname only, without a port, path or wildcard.","Enter a trusted destination. Leave blank for no IPv4 answer.","Enter a trusted destination. Leave blank for no IPv6 answer.","Enter four letters and five digits. Leave blank for all apps.","Optional label for this redirect.","Enter an IPv4 or IPv6 address, or clear to restore the preset."};
            panel(290,95,1020,690,25,PANEL,0x43627b);
            txt(348,164,5,FG,names[u->action-ROUTE_HOST]);
            txt(350,204,2,MUTED,tips[u->action-ROUTE_HOST]);
        } else {
        panel(290,95,1020,690,25,PANEL,0x43627b);
        txt(348,164,5,FG,u->action==SEARCH_LOG?"Search live activity":u->action==SET_TITLE?"Foreground title ID":u->action==SET_LABEL?"Profile name":u->action==ADD_URL?"Add HTTPS blocklist":u->action==ADD_ALLOW?"Allow domain":"Block domain");
        txt(350,204,2,MUTED,u->action==SEARCH_LOG?"Search a host, game name or title ID. Leave empty to clear.":u->action==SET_TITLE?"Enter the title ID from your console. Clear it to switch manually.":u->action==SET_LABEL?"Choose a label for your app or game. Profiles affect all console DNS.":u->action==ADD_URL?"Use a trusted direct .txt URL without a password or access token.":"Include the hostname only. All subdomains are covered.");
        }
        box(348,230,904,66,12,0x081323);
        const char *s=u->input;
        while(width(3,s)>840)s++;
        txt(370,272,3,*s?FG:DIM,*s?s:u->action>=ROUTE_HOST?"":u->action==SET_TITLE?"ABCD12345":u->action==SET_LABEL?"YouTube":"example.org");
        box(373+width(3,s),248,2,31,1,GREEN);
        for(int i=0;i<50;i++) {
            int x=349+i%10*91,y=322+i/10*65;
            char ch=keyboard[i/10][i%10];
            char label[]={u->upper?(char)toupper((unsigned char)ch):ch,0};
            box(x,y,82,56,11,i==u->key?GREEN:0x23364d);
            if(i==49 && (u->action==SET_LABEL || u->action==ROUTE_NAME || u->action==SEARCH_LOG)){mid(x+41,y+35,0,i==u->key?DARK:FG,"Space");continue;}
            mid(x+41,y+36,3,i==u->key?DARK:FG,label);
        }
        button(349,657,446,"Delete",u->key==50,false);
        button(805,657,445,u->action==ADD_URL?"Download":u->action>=SET_LABEL?"Continue":"Save rule",u->key==51,true);
        PROMPTS(800,747,{ACCEPT,u->key<50?"Type":"Select"},
            {SQUARE,"Delete"},{TRIANGLE,u->upper?"Lowercase":"Uppercase"},{OPTIONS,"Submit"},{BACK,"Cancel"});
    } else if(u->dialog==PICK) {
        panel(280,147,1040,590,26,PANEL,EDGE);
        txt(336,216,5,FG,"Import text file");
        txt(337,264,2,MUTED,INBOX);
        if(!u->nfiles) mid(800,459,3,FG,"Copy a .txt file here, then reopen this folder.");
        for(int i=0,start=u->file>=6?u->file-5:0;i<6 && i+start<u->nfiles;i++) {
            int y=322+i*59;
            if(i+start==u->file)focus(332,y-28,935,51);
            fit(354,y+6,2,FG,u->files[i+start],880);
        }
        PROMPTS(800,687,{u->nfiles?ACCEPT:NONE,"Import"},{BACK,"Cancel"});
    } else {
        panel(290,260,1020,360,25,PANEL,0x43627b);
        const char *t="", *d="";
        switch(u->dialog) {
        case CONFIRM_NEW:t="Install the verified update?";
            d="Your rules stay in place. Restart the service to use the new release.";break;
        case CONFIRM_OLD:t="Restore the previous release?";
            d="Automatic updates will turn off. Restart the service to finish restoring.";break;
        case EXIT_APP:t="Close netBlocker?";d="The separate DNS service can continue running.";break;
        case START_PROFILE:t="Start a 30-minute session?";
            d="This affects the whole console and overrides automatic selection.";break;
        case REMOVE:t=u->tab==PROFILES?"Remove this profile?":u->tab==LISTS?"Remove this list?":"Remove this rule?";
            d=u->tab==PROFILES?u->cfg.profiles[u->row-1].name:u->tab==LISTS?u->cfg.lists[u->row-1].source:u->cfg.rules[u->row-1].domain;break;
        case CONFIRM_MODE:t=u->col==LOCK?"Block all DNS queries?":u->col==OPEN?"Allow all DNS queries?":"Resume filtering?";
            d=u->col==LOCK?"Includes allow rules. Existing connections may stay open.":
            u->col==OPEN?"This bypasses all presets, personal rules and blocklists.":"Your enabled lists, rules and presets will apply again.";break;
        case WORKING:t="Reading blocklist";d="The current rules stay active while the new list is checked.";break;
        }
        txt(345,344,5,FG,t);fit(346,412,2,MUTED,d,915);
        if(u->dialog!=WORKING) {
            const char *action=u->dialog==REMOVE?"Remove":u->dialog==START_PROFILE?"Start session":
                u->dialog==CONFIRM_NEW?"Install":u->dialog==CONFIRM_OLD?"Restore":
                u->dialog==EXIT_APP?"Close app":"Confirm";
            box(346,469,908,1,0,EDGE);
            prompt(prompt(346,537,ACCEPT,action),537,BACK,"Cancel");
        }
    }
}
static const char *lookup_result(const DiagRow *r) {
    switch(r->result) {
    case DIAG_DENIED: return reasons[r->reason];
    case DIAG_REDIRECT:return "Redirected";
    case DIAG_SUPPRESSED:return "No address";
    case DIAG_TIMEOUT: return "Timeout";
    case DIAG_EMPTY_ANSWER: return "No records";
    case DIAG_TRUNCATED: return "Truncated";
    case DIAG_LOCAL_ERROR: return "Local error";
    case DIAG_DNS_RCODE:
        if(r->rcode==3) return "NXDOMAIN";
        if(r->rcode==2) return "SERVFAIL";
        if(r->rcode==5) return "Refused";
        return "DNS error";
    default: return "Answered";
    }
}
static C lookup_color(const DiagRow *r) {
    return r->reason==ROUTED?BLUE:r->result==DIAG_ANSWER?GREEN:r->result==DIAG_DENIED?CORAL:AMBER;
}
static void diagnostic_detail(const DiagRow *r) {
    const char *a="DNS returned an answer. Sign-in and",*b="game servers still need separate checks.";
    if(r->result==DIAG_DENIED) {
        switch(r->reason) {
        case NETWORK: a="The PSN preset blocked this lookup.";b="Check PSN sign-in separately.";break;
        case UPDATES: a="This is an update domain. Keep it blocked";b="while investigating the sign-in prompt.";break;
        case SESSION_BLOCK: a="Review the profile active at that time.";b="It can restrict globally allowed domains.";break;
        case LOCKED: a="Block all was active. It denies every";b="DNS lookup that reaches this service.";break;
        case METRICS: a="A telemetry block alone does not show";b="why a game failed to connect.";break;
        default: a="Review this rule before allowing a domain.";b="Check that the game actually needs it.";break;
        }
    } else if(r->reason==ROUTED) {
        a=r->result==DIAG_REDIRECT?"The redirect supplied this address.":"The redirect returned no record.";
        b="Compare this answer in lookup actions.";
    } else if(r->result==DIAG_EMPTY_ANSWER) {
        a="No records of this type were returned.";b="That can be normal for IPv6 lookups.";
    } else if(r->result==DIAG_DNS_RCODE) {
        a=r->rcode==3?"The resolver reported no such domain.":"The upstream resolver returned an error.";
        b="A local allow rule cannot fix this reply.";
    } else if(r->result==DIAG_TRUNCATED) {
        a="The UDP reply was incomplete.";b="This service does not handle TCP DNS.";
    } else if(r->result==DIAG_TIMEOUT || r->result==DIAG_LOCAL_ERROR) {
        a=r->result==DIAG_TIMEOUT?"The upstream resolver did not reply.":"The service could not complete the lookup.";
        b="Check your network and DNS settings.";
    }
    int x=980;
    txt(x,414,1,MUTED,"LOOKUP DETAILS");
    // Break long DNS names only at a visible character boundary.
    const char *s=r->domain;
    for(int line=0;line<4 && *s;line++) {
        char part[NAME];
        snprintf(part,sizeof part,"%s",s);
        size_t n=strlen(part);
        while(n && width(2,part)>510) part[--n]=0;
        if(line==3) fit(x,452+line*26,2,FG,s,510);
        else txt(x,452+line*26,2,FG,part);
        s+=n;
    }
    char type[24];
    if(r->type==1 || r->type==28) strcpy(type,r->type==1?"A":"AAAA");
    else snprintf(type,sizeof type,"Type %u",r->type);
    fmt(x,562,1,MUTED,"%s   /   %u %s   /   %s",type,r->hits,r->hits==1?"hit":"hits",*r->title?r->title:"No title signal");
    char label[100];
    if(r->reason==ROUTED) snprintf(label,sizeof label,"%s",lookup_result(r));
    else if(r->result==DIAG_DNS_RCODE) snprintf(label,sizeof label,"Upstream   /   %s   /   RCODE %u",lookup_result(r),r->rcode);
    else if(r->result==DIAG_DENIED) snprintf(label,sizeof label,"Blocked   /   %s",lookup_result(r));
    else snprintf(label,sizeof label,"%s   /   %s",lookup_result(r),reasons[r->reason]);
    fit(x,609,4,lookup_color(r),label,515);
    fit(x,645,1,MUTED,r->source,510);
    fit(x,675,1,BLUE,r->destination,510);
    txt(x,706,2,FG,a);
    txt(x,737,2,FG,b);
}
static void diagnostic_view(const nb_view_state *u) {
    const DiagPage *p=&u->diag;
    bool idle=p->mode==DIAG_IDLE,armed=p->mode==DIAG_ARMED,live=armed || p->mode==DIAG_RUNNING;
    txt(70,193,6,FG,"Game Network Diagnostics");
    char state[80];
    unsigned seconds=live?DIAG_SECONDS-p->elapsed:p->elapsed;
    snprintf(state,sizeof state,"%s   %02u:%02u",armed?"Waiting":live?"Recording":idle?"Ready":"Stopped",
             idle?DIAG_SECONDS/60:seconds/60,seconds%60);
    right(1526,189,4,live?GREEN:BLUE,state);
    const char *scope="All console DNS";
    if(*p->target) scope=p->target;
    const char *note="Other apps can appear here. A lookup cannot identify its owner.";
    if(*p->target) note=u->live.detector==2?"Only while this title is reported in front. Other apps can still appear.":"Capture waits for the selected game to be in front.";
    if(armed || (idle && *p->target)) note="Wait up to 5 min. The first lookup in focus starts a 5 min capture.";
    if(dns_limited(&u->live)) note="DNS listeners unavailable or limited. Check Overview for details.";
    fmt(72,239,2,dns_limited(&u->live) || (*p->target && u->live.detector!=2)?AMBER:MUTED,"%s     /     %s",scope,note);
    int x=70;
    if(idle) {
        panel(68,283,1464,495,22,PANEL,EDGE);
        const char *steps[]={"Start a five-minute capture","Switch to your game","Come back to review the results"};
        const char *tips[]={"Your filtering rules stay in effect.",
            "Reproduce the error once. Keep the netBlocker ELF running.",
            "Return to diagnostics in Activity to stop the capture early."};
        for(int i=0;i<3;i++) {
            int y=362+i*128;
            circ(137,y,27,0x203951);
            fmt(129,y+9,4,GREEN,"%d",i+1);
            txt(191,y,4,FG,steps[i]);txt(191,y+38,2,MUTED,tips[i]);
        }
        box(926,327,1,395,0,EDGE);
        txt(977,370,1,BLUE,"WHAT THIS TEST CAN SHOW");
        txt(977,420,2,FG,"See local blocks, upstream DNS replies");
        txt(977,451,2,FG,"and timeouts. Results stay in memory");
        txt(977,482,2,FG,"until cleared or the service stops.");
        txt(977,565,4,AMBER,"NP-102937-2");
        txt(977,612,2,FG,"Check PlayStation Network sign-in.");
        txt(977,643,2,FG,"DNS cannot verify your account or");
        txt(977,674,2,FG,"a connection to a game server.");
        x=hint(x,TRIANGLE,*p->target?"Arm capture":"Start capture");
        x=hint(x,SQUARE,"Choose app");
        hint(x,BACK,"Back");
        bool scopes=false;
        for(unsigned i=0;i<u->cfg.np;i++) if(*u->cfg.profiles[i].title) scopes=true;
        if(scopes) prompt_right(1528,840,PAD_LR,"Saved titles");
        else right(1528,847,2,MUTED,"Choose a title or keep all console DNS.");
        return;
    }
    const char *labels[]={"LOOKUPS","BLOCKED","OTHER DNS RESULTS","PSN PRESET BLOCKS"};
    unsigned counts[]={p->total,p->blocked,p->errors,p->psn};
    C colors[]={FG,CORAL,AMBER,BLUE};
    for(int i=0;i<4;i++) {
        int at=75+i*373;
        txt(at,293,0,MUTED,labels[i]);
        fmt(at,339,5,counts[i]?colors[i]:FG,"%u",counts[i]);
    }
    panel(68,368,854,410,20,PANEL,EDGE);
    panel(945,368,587,410,20,PANEL,EDGE);
    txt(105,414,1,MUTED,"FIRST");
    txt(214,414,1,DIM,"DOMAIN");
    txt(450,414,1,MUTED,"Issues only");
    toggle(607,407,p->issues);
    char pos[60];
    snprintf(pos,sizeof pos,"%u / %u",p->matches?p->index+1:0,p->matches);
    right(886,414,1,MUTED,pos);
    for(unsigned i=0;i<p->shown;i++) {
        const DiagRow *r=&p->rows[i];
        int y=476+65*i;
        if(i==p->index%DIAG_PAGE) focus(88,y-35,814,56);
        fmt(105,y,2,MUTED,"%02u:%02u",r->second/60,r->second%60);
        fit(214,y,2,FG,r->domain,488);
        right(884,y,2,lookup_color(r),lookup_result(r));
    }
    if(p->shown) diagnostic_detail(&p->rows[p->index%DIAG_PAGE]);
    else {
        mid(495,561,4,FG,p->total?"No matching results":live?"Waiting for DNS requests":"No DNS requests recorded");
        mid(495,606,2,MUTED,p->total?"Change the filter to show all domains.":live?"Switch to your game and reproduce the issue.":"Check the capture scope and console DNS.");
        txt(980,435,4,BLUE,"What to check");
        txt(980,492,2,FG,"Cached answers and other resolvers");
        txt(980,524,2,FG,"can leave gaps in this report.");
        txt(980,600,2,AMBER,"NP-102937-2 requires PSN sign-in.");
        txt(980,632,2,MUTED,"DNS cannot verify account status.");
    }
    if(p->confirm) {
        panel(68,798,1464,82,16,PANEL,AMBER);
        txt(101,848,3,FG,"Clear this report from memory?");
        hint(hint(1110,ACCEPT,"Clear"),BACK,"Cancel");
    } else {
        x=hint(x,PAD_UD,"Select");
        x=hint(x,PAD_LR,"Filter");
        if(p->shown) x=hint(x,ACCEPT,"Actions");
        x=live?hint(x,TRIANGLE,"Stop"):hint(x,SQUARE,"Clear");
        hint(x,BACK,"Back");
        if(p->omitted) {
            char info[64];snprintf(info,sizeof info,"%u lookups omitted from details",p->omitted);
            right(1528,847,1,AMBER,info);
        } else right(1528,847,1,MUTED,"DNS capture");
    }
}
static C sample_icon(const unsigned char *rgb,unsigned x,unsigned y) {
    const unsigned char *p=rgb+3*(y*TILE_EDGE+x);
    return ((C)p[0]<<16)|((C)p[1]<<8)|p[2];
}
static void app_icon(int x,int y,const AppTile *tile,unsigned index) {
    if(!tile->icon) {
        const C fills[]={0x285777,0x444779,0x25615c,0x68435e,0x345285};
        box(x,y,142,142,16,fills[index%5]);
        char initials[]={tile->name[0],0,0};
        const char *space=strchr(tile->name,' ');
        if(space && space[1]) initials[1]=space[1];
        mid(x+71,y+89,6,FG,initials);
        return;
    }
    int left=px(x),top=py(y),w=px(x+142)-left,h=py(y+142)-top;
    for(int j=0;j<h;j++) {
        unsigned fy=j*(TILE_EDGE-1)*256/(unsigned)h,v=fy>>8;
        for(int i=0;i<w;i++) {
            double dx=71-fabs((i+.5)*142/w-71),dy=71-fabs((j+.5)*142/h-71);
            if(dx<12 && dy<12 && (12-dx)*(12-dx)+(12-dy)*(12-dy)>144) continue;
            unsigned fx=i*(TILE_EDGE-1)*256/(unsigned)w,u=fx>>8;
            C a=mix(sample_icon(tile->rgb,u,v),sample_icon(tile->rgb,u+1,v),fx&255);
            C b=mix(sample_icon(tile->rgb,u,v+1),sample_icon(tile->rgb,u+1,v+1),fx&255);
            dot(left+i,top+j,mix(a,b,fy&255),255);
        }
    }
}
static void apps_view(const nb_view_state *u) {
    const AppPage *p=&u->apps;
    const char *titles[]={"Choose an app or game","Assign an app or game","Choose a redirect scope","Choose a capture scope"};
    txt(70,180,6,FG,titles[p->purpose]);
    char status[96];
    if(p->total) snprintf(status,sizeof status,"%u titles     /     Page %u of %u",p->total,
        p->first/TILE_COUNT+1,(p->total+TILE_COUNT-1)/TILE_COUNT);
    else strcpy(status,p->loading?"Loading library":"Library unavailable");
    right(1528,174,3,BLUE,status);
    if(p->shown) fit(72,223,2,MUTED,p->tiles[p->cursor].name,930);
    const char *source=p->flags&CAPPED?"Library limit reached":p->loading?"Loading covers":
        p->flags&FROM_API?"ShadowMountPlus":p->flags&FROM_DISK?"Local metadata only":"";
    right(1528,223,1,MUTED,source);
    if(!p->shown) {
        panel(68,263,1464,500,24,PANEL,EDGE);
        mid(800,445,5,FG,p->loading?"Reading your library":p->flags&CATALOG_FAILED?"Could not load the library":"No readable titles found");
        mid(800,514,3,MUTED,p->loading?"You can go back while the list loads.":"Check the local ShadowMountPlus API on port 10101.");
        if(!p->loading) mid(800,579,2,BLUE,p->purpose==DIAG_APP?"You can still capture all console DNS.":"You can still enter a title ID manually.");
    }
    for(unsigned i=0;i<p->shown;i++) {
        int x=70+(i%TILE_COLS)*296,y=252+(i/TILE_COLS)*271;
        const AppTile *t=p->tiles+i;
        bool selected=i==p->cursor;
        if(selected) {
            box(x-4,y-4,279,259,21,GREEN);
            box(x,y,271,251,17,0x203951);
        } else panel(x,y,271,251,17,PANEL,EDGE);
        app_icon(x+64,y+17,t,i);
        for(unsigned j=0;j<u->cfg.np;j++) if(!strcmp(t->id,u->cfg.profiles[j].title)) {
            circ(x+238,y+29,13,GREEN);check(x+238,y+29,7,DARK);break;
        }
        int width_px=width(3,t->name);
        if(width_px<=241) mid(x+135,y+198,3,FG,t->name);
        else fit(x+15,y+198,3,FG,t->name,241);
        mid(x+135,y+231,1,selected?GREEN:MUTED,t->id);
    }
    int x=p->shown && !p->loading?hint(70,ACCEPT,"Choose"):70;
    x=hint(x,SQUARE,p->purpose==DIAG_APP?"All console DNS":"Manual entry");
    if(!p->loading) x=hint(x,TRIANGLE,p->shown?"Refresh":"Retry");
    hint(x,BACK,"Back");
    if(p->total>TILE_COUNT) prompt_right(1528,840,BUMPERS,"Pages");
}
static const char *route_fields[]={"Hostname","IPv4 destination","IPv6 destination","While game is active","Rule name","Include subdomains","Enabled","Review and save"};
static const char *dns_label(const Config *c) {
    return *c->routes.custom?c->routes.custom:addresses[c->resolver];
}
static void routing_view(const nb_view_state *u) {
    const RoutePanel *p=&u->routing;
    const Routing *set=&u->cfg.routes;
    const Route *d=&p->draft;
    int x=70;
    if(u->dialog==LOOKUP_MENU) {
        const DiagRow *row=&u->diag.rows[u->diag.index%DIAG_PAGE];
        txt(70,193,6,FG,"Lookup actions");
        fit(72,242,3,BLUE,row->domain,1430);
        panel(68,284,777,495,22,PANEL,EDGE);
        const char *actions[]={"Create or edit redirect","Compare with upstream DNS","Block domain","Allow domain","Open title profile"};
        for(unsigned i=0;i<5;i++) {
            int y=355+i*89;
            if(p->choice==i) focus(92,y-41,728,68);
            txt(124,y,4,p->choice==i?FG:MUTED,actions[i]);
        }
        txt(912,346,1,MUTED,"CAPTURED RESULT");
        txt(912,395,5,lookup_color(row),lookup_result(row));
        fit(912,436,2,BLUE,row->destination,595);
        fmt(912,492,2,FG,"Foreground    %s",*row->title?row->title:"Unknown");
        fmt(912,535,2,FG,"First   %02u:%02u       Last   %02u:%02u       Hits   %u",
            row->second/60,row->second%60,row->last/60,row->last%60,row->hits);
        fit(912,579,1,MUTED,row->source,575);
        box(912,609,585,1,0,EDGE);
        const char *info[]={"Review the scope and supply a trusted IP.","Sends this name to your configured resolver.","Review a personal block including subdomains.","Review an exception including subdomains.","Uses the observed title ID to open Games."};
        fit(912,663,2,FG,info[p->choice],590);
        if(*p->info) fit(912,718,1,GREEN,p->info,575);
        else txt(912,718,1,MUTED,"A foreground signal cannot identify the requesting app.");
        hint(hint(x,ACCEPT,"Choose"),BACK,"Back");
        return;
    }
    bool list=u->dialog==ROUTE_LIST,review=u->dialog==ROUTE_REVIEW;
    txt(70,190,6,FG,list?"Network routing":review?"Review changes":p->slot==MAX_ROUTES?"New redirect":"Edit redirect");
    if(p->remaining) fmt(1190,181,3,AMBER,"Test timer     %02u:%02u",p->remaining/60,p->remaining%60);
    else right(1526,185,3,set->paused || u->cfg.mode!=FILTER?AMBER:GREEN,set->paused?"Redirects paused":u->cfg.mode==FILTER?"Filter mode":"Filter mode required");
    if(review) {
        const char *titles[]={"Save this redirect?","Test for five minutes?","Delete this redirect?",set->paused?"Resume saved redirects?":"Pause all redirects?","Import disabled redirects?","Export saved redirects?","Change upstream DNS?"};
        const char *notes[]={"Saved changes end any temporary test. Existing blocks still apply.",
            "The temporary rule is enabled for five minutes. Saved rules remain on disk.",
            "This removes the saved rule and ends any active test.",
            set->paused?"Enabled rules apply again in Filter mode.":"This stops any test. Saved redirects stay in place.",
            "Merge rules from " ROUTE_IN ". Duplicates cancel the entire import.",
            "Replace " ROUTE_OUT " with all saved redirects.",
            "The server can see forwarded DNS names. Use only a resolver you trust."};
        txt(72,242,2,MUTED,notes[p->command]);
        panel(68,285,1464,495,22,PANEL,EDGE);
        txt(115,354,5,FG,titles[p->command]);
        if(p->command<=DELETE_ROUTE) {
            char scope[128];
            snprintf(scope,sizeof scope,"%s     /     %s     /     %s",*d->title?d->title:"Whole console",
                d->children?"Includes subdomains":"Exact hostname",d->enabled || p->command==TEST_ROUTE?"Enabled":"Disabled");
            txt(116,407,3,BLUE,scope);
            const char *s=d->domain;
            for(int j=0;j<4 && *s;j++) {
                char t[NAME];strcpy(t,s);
                size_t len=strlen(t);while(len && width(2,t)>1350)t[--len]=0;
                txt(116,456+j*28,2,FG,t);s+=len;
            }
            fmt(116,591,3,FG,"IPv4      %s",*d->v4?d->v4:"No address");
            fmt(116,637,3,FG,"IPv6      %s",*d->v6?d->v6:"No address");
            fit(116,709,2,AMBER,*p->info?p->info:"Other apps can use the same domain. Cached answers may persist after changes.",1340);
        } else {
            if(p->command==CUSTOM_DNS) {
                fmt(116,461,3,MUTED,"Current     %s",dns_label(&u->cfg));
                fmt(116,519,3,GREEN,"New           %s",*p->resolver?p->resolver:addresses[u->cfg.resolver]);
                txt(116,627,2,AMBER,"This changes DNS for all forwarded requests, including system services.");
            } else {
                fmt(116,462,4,BLUE,"%u saved redirects",set->count);
                txt(116,540,2,MUTED,"Personal rules, profiles and blocklists stay in place.");
            }
        }
        const char *actions[]={"Save","Start test","Delete",set->paused?"Resume":"Pause","Import","Export","Apply"};
        hint(hint(x,ACCEPT,actions[p->command]),BACK,"Cancel");
        return;
    }
    txt(72,237,2,MUTED,list?"Route DNS names to trusted IP addresses. Blocking rules always take priority.":"One or both destination addresses are required. Leave the title ID empty for the whole console.");
    panel(68,273,901,504,20,PANEL,EDGE);
    panel(991,273,541,504,20,PANEL,EDGE);
    if(list) {
        const char *commands[]={"+   New redirect","All redirects","Upstream DNS","Import redirects","Export redirects","Temporary test"};
        unsigned first=p->cursor>7?p->cursor-7:0;
        for(unsigned i=first;i<first+8 && i<FIRST_ROUTE+set->count;i++) {
            int y=325+(i-first)*59;
            if(p->cursor==i) focus(89,y-32,857,48);
            if(i<FIRST_ROUTE) {
                txt(114,y,3,i==0?GREEN:FG,commands[i]);
                if(i==MASTER_SWITCH) toggle(889,y-7,!set->paused);
                else if(i==UPSTREAM_DNS) right(921,y,2,BLUE,*set->custom?"Custom":addresses[u->cfg.resolver]);
                else if(i==TRIAL_ITEM) right(921,y,2,BLUE,p->remaining?"Stop test":"Idle");
            } else {
                const Route *r=set->items+i-FIRST_ROUTE;
                circ(121,y-7,5,r->enabled?GREEN:DIM);
                fit(143,y,3,FG,*r->name?r->name:r->domain,540);
                right(921,y,2,r->enabled?BLUE:DIM,!r->enabled?"Disabled":*r->title?r->title:"Console");
            }
        }
        fmt(1028,328,1,MUTED,"SAVED REDIRECTS     %u / %u",set->count,MAX_ROUTES);
        const Route *r=p->cursor>=FIRST_ROUTE?set->items+p->cursor-FIRST_ROUTE:
            p->cursor==TRIAL_ITEM && p->remaining?&p->trial:NULL;
        if(r) {
            fit(1028,388,4,FG,r->domain,466);
            txt(1028,436,2,BLUE,r->children?"Includes subdomains":"Exact hostname");
            fmt(1028,482,2,FG,"Scope    %s",*r->title?r->title:"Whole console");
            txt(1028,556,1,MUTED,"DESTINATIONS");
            txt(1028,601,2,FG,*r->v4?r->v4:"No IPv4 answer");
            fit(1028,642,1,FG,*r->v6?r->v6:"No IPv6 answer",460);
            txt(1028,723,1,MUTED,p->cursor==TRIAL_ITEM?"Stopping the test restores saved rules.":
                r->enabled?"Changes take effect after saving.":"Enable this rule in the editor to use it.");
        } else {
            const char *heads[]={"DNS redirects","Pause or resume","Resolver","Import rules","Export rules","Five-minute test"};
            const char *tips[]={"Set a hostname and a destination.","Suspend all redirects at once.","Enter a trusted IPv4 or IPv6 address.","Copy routes.nbr into the import folder.","Save rules to routes-export.nbr.","Start a test from the redirect editor."};
            const char *more[]={"Optionally limit it to a game session.","Blocking continues as configured.","Clear the field to restore the preset.","Review each rule before enabling it.","The file contains private hostnames.","Results appear in Diagnostics."};
            unsigned i=p->cursor;
            txt(1028,400,5,FG,heads[i]);txt(1028,466,2,FG,tips[i]);txt(1028,507,2,FG,more[i]);
            box(1028,568,462,1,0,EDGE);
            txt(1028,628,1,MUTED,"CURRENT UPSTREAM DNS");
            fit(1028,679,2,BLUE,dns_label(&u->cfg),460);
        }
        x=hint(x,ACCEPT,p->cursor>=FIRST_ROUTE?"Edit":p->cursor==MASTER_SWITCH?
            (set->paused?"Review resume":"Review pause"):p->cursor==TRIAL_ITEM && p->remaining?"Stop test":"Select");
        if(p->cursor>=FIRST_ROUTE) x=hint(x,SQUARE,"Remove");
        if(p->remaining && p->cursor==TRIAL_ITEM) x=hint(x,TRIANGLE,"Edit and keep");
        hint(x,BACK,"Back");
        prompt_right(1527,840,OPTIONS,set->paused?"Resume all":"Pause all");
    } else {
        const char *values[]={d->domain,d->v4,d->v6,*d->title?d->title:"Whole console",d->name};
        for(unsigned i=0;i<=SAVE_FIELD;i++) {
            int y=325+i*59;
            if(p->field==i) focus(89,y-32,857,48);
            txt(113,y,3,i==SAVE_FIELD?GREEN:FG,route_fields[i]);
            if(i==SUB_FIELD || i==ENABLE_FIELD) toggle(889,y-7,i==SUB_FIELD?d->children:d->enabled);
            else if(i<=LABEL_FIELD) fit(436,y,2,*values[i]?BLUE:DIM,*values[i]?values[i]:i==0?"Enter a hostname":"Optional",475);
        }
        txt(1028,329,1,MUTED,"HOW IT APPLIES");
        txt(1028,394,4,FG,*d->title?"While game is active":"Whole console");
        if(*d->title) {
            fmt(1028,441,2,BLUE,"Title ID    %s",d->title);
            txt(1028,485,1,AMBER,"Applies when this game is in front.");
        } else {
            txt(1028,441,2,MUTED,"All apps using this DNS service");
            txt(1028,476,2,MUTED,"can receive this answer.");
        }
        box(1028,523,462,1,0,EDGE);
        txt(1028,576,1,MUTED,"DNS ONLY");
        txt(1028,620,2,FG,"Missing address families return empty.");
        txt(1028,659,2,FG,"Ports and TLS checks stay unchanged.");
        bool setting=p->field==SUB_FIELD || p->field==ENABLE_FIELD;
        const char *help=p->field==SUB_FIELD?(d->children?"Matches this host and its subdomains.":"Matches only this exact hostname."):
            p->field==ENABLE_FIELD?(d->enabled?"This rule can apply after saving.":"This rule stays inactive when saved."):
            p->field==TITLE_FIELD?"Leave blank to apply across the console.":"New lookups use a 10-second TTL.";
        txt(1028,720,1,BLUE,help);
        x=hint(x,ACCEPT,setting?"Toggle":p->field==TITLE_FIELD?"Browse apps":p->field==SAVE_FIELD?"Review":"Edit");
        if(setting) x=hint(x,PAD_LR,"Off / On");
        if(p->field==TITLE_FIELD && *d->title) x=hint(x,SQUARE,"Clear ID");
        x=hint(x,TRIANGLE,"Test 5 min");
        hint(x,BACK,"Cancel");
        prompt_right(1527,840,OPTIONS,"Review and save");
    }
}
const uint32_t *render_close_guide(void) {
    if(!pixels) return NULL;
    background(false);
    logo();
    panel(266,170,1068,560,30,PANEL,0x355366);
    mid(800,255,1,GREEN,"MEDIA APP");
    mid(800,331,5,FG,"Close netBlocker from the PS5 home screen");
    for(int i=0;i<3;i++) {
        int y=404+i*62;
        circ(430,y,19,0x203e52);
        fmt(424,y+7,1,GREEN,"%d",i+1);
    }
    prompt(474,404,PS_BUTTON,"Hold to go home");
    txt(474,474,2,FG,"Highlight netBlocker under Media.");
    prompt(850,466,OPTIONS,"Open menu");
    txt(474,536,2,FG,"Select Close App.");
    mid(800,596,1,MUTED,"The separate DNS service can keep running.");
    PROMPTS(800,658,{ACCEPT,"or"},{BACK,"Return to netBlocker"});
    return pixels;
}
#ifdef NB_RELEASE_LINK
// Keep the quiet zone and each module aligned to physical pixels.
static void draw_release_link(int cx,int cy) {
    enum { modules=sizeof release_qr/sizeof *release_qr, quiet=4 };
    int unit=(int)(300*scale/(modules+quiet*2));
    if(unit<1) return;
    int side=unit*(modules+quiet*2);
    int left=px(cx)-side/2,top=py(cy)-side/2;
    for(int y=0;y<side;y++) {
        int row=y/unit-quiet;
        for(int x=0;x<side;x++) {
            int col=x/unit-quiet;
            bool dark=row>=0 && row<modules && col>=0 && col<modules && release_qr[row][col]=='1';
            dot(left+x,top+y,dark?0x000000:0xffffff,255);
        }
    }
}
#endif
static void disconnected(const LinkStatus *connection) {
    enum LinkIssue issue=connection?connection->issue:LINK_CONNECTING;
    const char *title,*action,*detail;
    switch(issue) {
    case LINK_CONNECTING:
    case LINK_REFUSED:
        title=issue==LINK_REFUSED?"No service answered":"Waiting for the service";
        action="Start netBlocker.elf v" NB_VERSION " once in your loader.";
        detail="Already started it? Check the log before trying again.";
        break;
    case LINK_DENIED:
        title="Connection denied";
        action="Check the dashboard network permissions and loader.";
        detail="The console denied access to the local service.";
        break;
    case LINK_TIMEOUT:
        title="Service timed out";
        action="Check the service heartbeat in the log.";
        detail="Give it time to recover before restarting the ELF.";
        break;
    case LINK_REJECTED:
        title="Pairing rejected";
        action="Use the dashboard and ELF from the same build.";
        detail="Check the service version and build ID in the log.";
        break;
    case LINK_INVALID:
        title="Incompatible response";
        action="Check the dashboard and ELF came from one build.";
        detail="Check which service is using local TCP port 19780.";
        break;
    default:
        title="Connection interrupted";
        action="Check the service log for startup or network errors.";
        detail="Wait for the next retry before restarting the ELF.";
        break;
    }
    logo();
    panel(176,160,1248,580,30,PANEL,0x355366);
    C accent=issue==LINK_CONNECTING?GREEN:AMBER;
    circ(248,235,6,accent);
    txt(268,242,1,accent,"DASHBOARD CONNECTION");
    fit(239,316,5,FG,title,730);
    fit(241,378,3,FG,action,730);
    fit(241,419,2,MUTED,detail,730);
    box(241,463,713,1,0,EDGE);
    fit(241,516,2,BLUE,"Dashboard   v" NB_VERSION "     /     Build ID   " NB_BUILD_ID,730);
    txt(241,557,2,MUTED,"/data/netBlocker/service.log");
    if(connection && *connection->detail && issue!=LINK_REJECTED)
        fit(241,595,1,MUTED,connection->detail,730);
    txt(241,661,2,GREEN,"Retrying automatically");
#ifdef NB_RELEASE_LINK
    draw_release_link(1190,405);
    mid(1190,611,3,FG,"Official release v" NB_VERSION);
    mid(1190,649,1,MUTED,"github.com/prastegar/netblocker");
#else
    shield(1190,387,94);
    mid(1190,563,3,FG,"Local build");
    mid(1190,605,1,MUTED,"Use the ELF from this build.");
#endif
#if defined(PS5) || defined(NB_CONSOLE_PREVIEW)
    PROMPTS(818,654,{BACK,"How to close"});
#else
    PROMPTS(818,654,{BACK,"Close UI"});
#endif
}
const uint32_t *render_view(const nb_view_state *u,const LinkStatus *connection) {
    if(!pixels) return NULL;
    background(u && u->tab==HOME);
    if(!u) {
        disconnected(connection);
        return pixels;
    }
    header(u);
    if(u->dialog==APP_PICKER) {apps_view(u);goto toast;}
    if(u->dialog>=ROUTE_LIST) {routing_view(u);goto toast;}
    if(u->dialog==DIAGNOSTICS) {diagnostic_view(u);goto toast;}
    if(u->tab==HOME)home(u);else if(u->tab==PROFILES)profiles_view(u);else directory_view(u);
    if(u->dialog!=NORMAL) {dialog(u);goto toast;}
    int x=hint(70,PAD_ALL,"Navigate");
    bool item=u->row && (u->tab==LISTS || u->tab==RULES);
    bool is_switch=(u->tab==HOME && u->row>0 && u->row<=3) ||
        (u->tab==LISTS && (u->row || u->col==2));
    if(u->tab!=LOG || u->live.used)
        x=hint(x,ACCEPT,is_switch?"Toggle":item?"Switch action":u->tab==LOG?"Review":"Select");
    if(u->tab==PROFILES && u->row) {
        x=hint(x,SQUARE,"Remove");
        x=hint(x,TRIANGLE,timer_active(&u->cfg) && u->cfg.manual==(unsigned)u->row?"Stop timer":"Start 30 min");
    }
    if(u->tab==LOG) {
        x=hint(x,SQUARE,"Search");
        if(*u->tools.search) x=hint(x,LEFT,"Clear filter");
    }
    if(u->tab==HOME) x=hint(x,SQUARE,"Network tools");
    if(item)x=hint(x,SQUARE,"Remove");
    if(item && u->tab==LISTS)x=hint(x,TRIANGLE,"Refresh");
    if(u->tab==HOME && dns_limited(&u->live)) x=hint(x,TRIANGLE,"DNS details");
#if defined(PS5) || defined(NB_CONSOLE_PREVIEW)
    hint(x,BACK,"How to close");
#else
    hint(x,BACK,"Close UI");
#endif
    if(u->tab==HOME) {
        const UpdateState *v=&u->updates;
        prompt_right(1528,840,OPTIONS,v->pending?"Restart required":v->available?"Update available":"netBlocker updates");
    } else if(u->tab==PROFILES) prompt_right(1528,840,OPTIONS,"Browse apps");
    else if(u->tab==LISTS) prompt_right(1528,840,OPTIONS,"Schedule");
    else if(u->tab==RULES) prompt_right(1528,840,OPTIONS,"Network routing");
    else right(1528,847,0,DIM,"netBlocker   /   " NB_VERSION);
toast:
    if(u->now<u->message_until) {
        /* Replace the entire footer while a notice is up. A partial overlap
           can leave a label beside the wrong button. */
        if(u->dialog==NORMAL || u->dialog>=DIAGNOSTICS)
            box(64,794,1472,87,18,0x091323);
        int w=width(2,u->message)+80;if(w>1450)w=1450;
        panel(800-w/2,803,w,73,18,0x25445b,0x518396);
        fit(840-w/2,848,2,FG,u->message,w-80);
    }
    return pixels;
}
