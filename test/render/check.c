/* Copyright (C) 2026 The Silver Age.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "grid.h"
#include "terminal.h"
#include <assert.h>
#include <locale.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void feed(Terminal *t, const char *s)
{
    terminal_feed(t,(const unsigned char *)s,strlen(s));
}

static void ppm(const char *path, const uint32_t *p, int w, int h)
{
    FILE *f = fopen(path,"wb");
    assert(f);
    fprintf(f,"P6\n%d %d\n255\n",w,h);
    for (int i=0;i<w*h;++i) {
        unsigned char rgb[] = {p[i]>>16,p[i]>>8,p[i]};
        assert(fwrite(rgb,1,3,f)==3);
    }
    assert(!fclose(f));
}

int main(int argc, char **argv)
{
    assert(argc==6);
    assert(setlocale(LC_CTYPE,"C.UTF-8"));
    int stride;
    size_t bytes;
    assert(buffer_layout(1,3,&stride,&bytes)==0 && stride==4 && bytes==12);
    assert(buffer_layout(INT_MAX,1,&stride,&bytes)!=0);
    struct font *font=font_open_styles(argv[1],NULL,argv[2],argv[3],argv[4],16);
    assert(font);
    int gx=font_width(font), gy=font_height(font), w=80*gx,h=24*gy;
    uint32_t *pixels=malloc((size_t)w*h*4);
    Terminal *t=malloc(sizeof *t);
    assert(pixels && t);
    const char *inputs[]={
        "ASCII box: ┌─┐ │ └─┘\r\n\033[1mBold\033[0m \033[3mItalic\033[0m "
        "\033[4mUnderline\033[0m \033[9mStrike\033[0m \033[7mInverse\033[0m\r\n"
        "\033[38;2;10;200;100;48;2;70;30;120mTruecolor\033[0m 界",
        "hello 界 world\r\nsecond line"
    };
    const char *names[]={"decorations","selection"};
    for(int n=0;n<2;++n) {
        assert(terminal_init(t,gx,gy,w,h,-1,terminal_defaults()));
        feed(t,inputs[n]);
        if(n) {
            terminal_selectStart(t,0,0,false);
            terminal_selectUpdate(t,gx*12,0);
            size_t len;
            free(terminal_selectFinish(t,&len));
        }
        screen_draw(font,t->cf,pixels,w,h,w,0,0,255,false);
        char path[1024];
        snprintf(path,sizeof path,"%s/%s.ppm",argv[5],names[n]);
        ppm(path,pixels,w,h);
        terminal_free(t);
    }
    TerminalOptions opts=terminal_defaults();
    opts.bg=0x204080;
    assert(terminal_init(t,gx,gy,w,h,-1,opts));
    feed(t," \033[48;2;32;64;128m \033[49m \033[8mX\033[0mA");
    screen_setCursorStyle(t->cf,CS_hidden);
    uint32_t *transparent=malloc((size_t)w*h*4);
    assert(transparent);
    screen_draw(font,t->cf,transparent,w,h,w,0,opts.bg,0,false);
    for(unsigned a=0;a<=255;a+=a==0?128:127) {
        screen_draw(font,t->cf,pixels,w,h,w,0,opts.bg,a,false);
        uint32_t bg=(a<<24)|(((32*a+127)/255)<<16)|(((64*a+127)/255)<<8)|((128*a+127)/255);
        assert(pixels[0]==bg && pixels[gx]==0xff204080 && pixels[2*gx]==bg);
        for(int y=0;y<gy;++y)
            for(int x=3*gx;x<4*gx;++x) assert(pixels[y*w+x]==bg);
        for(int i=0;i<w*h;++i) {
            unsigned alpha=pixels[i]>>24;
            assert(((pixels[i]>>16)&255)<=alpha && ((pixels[i]>>8)&255)<=alpha && (pixels[i]&255)<=alpha);
            unsigned g=transparent[i]>>24;
            unsigned expected=g+(255-g)*a/255;
            if (i%w>=gx && i%w<2*gx && i/w<gy) expected=255;
            assert(abs((int)alpha-(int)expected)<=1);
            for (unsigned backdrop=0;backdrop<=255;backdrop+=255)
                for (unsigned shift=0;shift<=16;shift+=8) {
                    unsigned actual=((pixels[i]>>shift)&255)+(backdrop*(255-alpha)+127)/255;
                    unsigned base=(opts.bg>>shift)&255;
                    unsigned expected_rgb=((transparent[i]>>shift)&255)+
                        ((255-g)*(a*base+(255-a)*backdrop)+32512)/65025;
                    assert(abs((int)actual-(int)expected_rgb)<=2);
                }
        }
    }
    free(transparent);
    /* Cursor overlays and decorations remain opaque over a clear background. */
    screen_setCursorPos(t->cf,0,0);
    t->cf->cursor.color=0x123456;
    for (CursorStyle style=CS_filled_block;style<=CS_bar;++style) {
        screen_setCursorStyle(t->cf,style);
        screen_draw(font,t->cf,pixels,w,h,w,0,opts.bg,0,false);
        int y=style==CS_underline?gy-1:0;
        assert(pixels[y*w]==0xff123456);
    }
    screen_setCursorStyle(t->cf,CS_hidden);
    Cell *cell=screen_getCell(t->cf,0,0);
    cell->flags=CELL_DEFAULT_BG|CELL_WRAP|CELL_STRIKE;
    screen_draw(font,t->cf,pixels,w,h,w,0,opts.bg,0,true);
    assert(pixels[gx-1]==0xffffffff);
    assert(pixels[((gy-1)*5/8)*w]==0xffffffff);
    cell->flags=CELL_DEFAULT_BG|CELL_INVERSE;
    screen_draw(font,t->cf,pixels,w,h,w,0,opts.bg,0,false);
    assert(pixels[0]==0xffffffff);
    feed(t,"\033[2;1H\033[1;3mA");
    screen_draw(font,t->cf,pixels,w,h,w,0,opts.bg,255,false);
    bool ink=false;
    for(int y=gy;y<2*gy;++y)
        for(int x=0;x<gx;++x) if(pixels[y*w+x]!=0xff204080) ink=true;
    assert(ink);
    /* The buffer stride is in pixels and padding must remain untouched. */
    uint32_t padded[6*9];
    for(size_t i=0;i<sizeof padded/sizeof *padded;++i) padded[i]=0xdeadbeef;
    screen_draw(font,t->cf,padded,5,6,9,1,opts.bg,128,false);
    for(int y=0;y<6;++y) {
        for(int x=0;x<5;++x) assert(padded[y*9+x]==0x80102040);
        for(int x=5;x<9;++x) assert(padded[y*9+x]==0xdeadbeef);
    }
    terminal_free(t);
    free(t);
    free(pixels);
    font_close(font);
    puts("render checks passed");
}
