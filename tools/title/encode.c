// Fixed artwork formats. BC7 mode 6 with opaque endpoints, single surface.
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <assert.h>

static void word(uint32_t x) {
    for(int k=0;k<32;k+=8) putchar((x>>k)&255);
}
static unsigned char rgb[2160][3840][3];
static void block(int x,int y) {
    unsigned char *p[16];
    int lo=0,hi=0,luma[16],index[16];
    for(int i=0;i<16;i++) {
        p[i]=rgb[y+i/4][x+i%4];
        luma[i]=p[i][0]+2*p[i][1]+p[i][2];
        if(luma[i]<luma[lo]) lo=i;
        if(luma[i]>luma[hi]) hi=i;
    }
    int range=luma[hi]-luma[lo];
    for(int i=0;i<16;i++) index[i]=range?(15*(luma[i]-luma[lo])+range/2)/range:0;
    if(index[0]>7) {
        int t=lo;lo=hi;hi=t;
        for(int i=0;i<16;i++) index[i]=15-index[i];
    }
    uint64_t a=64,b=1;
    for(int i=0;i<3;i++) {
        a|=(uint64_t)(p[lo][i]>>1)<<(7+14*i);
        a|=(uint64_t)(p[hi][i]>>1)<<(14+14*i);
    }
    a|=(uint64_t)32767<<49;
    for(int i=0;i<16;i++) b|=(uint64_t)index[i]<<(i?4*i:1);
    word(a);word(a>>32);word(b);word(b>>32);
}
int main(int argc,char **argv) {
    if(argc!=2 || strcmp(argv[1],"dds")) return 1;
    if(fread(rgb,1,sizeof rgb,stdin)!=sizeof rgb) return 1;
    const uint32_t dds[]={0x20534444,124,0x81007,2160,3840,3840*2160,0,1,
        0,0,0,0,0,0,0,0,0,0,0,32,4,0x30315844,0,0,0,0,0,0x1000,0,0,0,0,98,3,0,1,0};
    assert(sizeof dds==148);
    for(int i=0;i<37;i++) word(dds[i]);
    for(int y=0;y<2160;y+=4) for(int x=0;x<3840;x+=4) block(x,y);
    return 0;
}
