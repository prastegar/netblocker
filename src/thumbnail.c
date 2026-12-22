// Decode bounded 8-bit, non-interlaced PNGs on the service worker.
// Keep image parsing and zlib out of the Media executable.
#include "catalog.h"
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

static uint32_t be32(const unsigned char *p) {
    return ((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|p[3];
}
static int paeth(int a,int b,int c) {
    int p=a+b-c,x=abs(p-a),y=abs(p-b),z=abs(p-c);
    return x<=y && x<=z?a:y<=z?b:c;
}
bool catalog_png(const unsigned char *src,size_t len,unsigned char rgb[TILE_BYTES]) {
    if(!src || len<57 || len>4*1024*1024 || memcmp(src,"\x89PNG\r\n\x1a\n",8) ||
       be32(src+8)!=13 || memcmp(src+12,"IHDR",4)) return false;
    unsigned w=be32(src+16),h=be32(src+20),type=src[25];
    unsigned bpp=type==6?4:type==2?3:type==4?2:type==3 || type==0?1:0;
    if(!w || !h || w>1024 || h>1024 || !bpp || src[24]!=8 || src[26] || src[27] || src[28]) return false;
    unsigned char *packed=malloc(len),*data=NULL;
    if(!packed) return false;
    bool ok=false,ended=false;
    const unsigned char *palette=NULL,*alpha=NULL;
    size_t colors=0,alphas=0,used=0;
    for(size_t pos=8;pos+12<=len;) {
        size_t n=be32(src+pos);
        const unsigned char *key=src+pos+4,*value=key+4;
        if(n>len-pos-12 || crc32(0,key,(uInt)n+4)!=be32(value+n)) goto done;
        if(!memcmp(key,"IDAT",4)) {memcpy(packed+used,value,n);used+=n;}
        else if(!memcmp(key,"PLTE",4)) {
            if(n%3 || n>768) goto done;
            palette=value;colors=n/3;
        } else if(!memcmp(key,"tRNS",4)) {alpha=value;alphas=n;}
        else if(!memcmp(key,"IEND",4)) {ended=n==0;break;}
        else if(pos!=8 && !(key[0]&32)) goto done;
        pos+=12+n;
    }
    if(!ended || !used) goto done;
    size_t stride=1+w*bpp;
    uLongf bytes=stride*h;
    data=malloc(bytes);
    if(!data || uncompress(data,&bytes,packed,used)!=Z_OK || bytes!=stride*h) goto done;
    for(unsigned y=0;y<h;y++) {
        unsigned char *row=data+y*stride+1;
        unsigned filter=row[-1];
        if(filter>4) goto done;
        for(unsigned x=0;x<w*bpp;x++) {
            int a=x>=bpp?row[x-bpp]:0,b=y?(row-stride)[x]:0,c=y && x>=bpp?(row-stride)[x-bpp]:0;
            row[x]+=(unsigned char)(filter==1?a:filter==2?b:filter==3?(a+b)/2:filter==4?paeth(a,b,c):0);
        }
    }
    // Fit the entire cover in a square. Transparent pixels use the panel background.
    unsigned side=w>h?w:h,tw=w*TILE_EDGE/side,th=h*TILE_EDGE/side;
    if(!tw || !th) goto done;
    for(unsigned y=0;y<TILE_EDGE;y++) for(unsigned x=0;x<TILE_EDGE;x++) {
        unsigned u=x-(TILE_EDGE-tw)/2,v=y-(TILE_EDGE-th)/2;
        unsigned char *dst=rgb+3*(y*TILE_EDGE+x);
        unsigned char bg[3]={17,31,52};
        if(u>=tw || v>=th) {memcpy(dst,bg,3);continue;}
        const unsigned char *p=data+1+(v*h/th)*stride+(u*w/tw)*bpp;
        unsigned opacity=type==6?p[3]:type==4?p[1]:255;
        if(type==3) {
            if(*p>=colors) goto done;
            if(*p<alphas) opacity=alpha[*p];
            p=palette+3*(*p);
        }
        for(unsigned k=0;k<3;k++) dst[k]=(unsigned char)((p[type==0 || type==4?0:k]*opacity+bg[k]*(255-opacity))/255);
    }
    ok=true;
done:
    free(data);free(packed);return ok;
}
