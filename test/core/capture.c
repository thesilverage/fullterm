/* Copyright (C) 2026 The Silver Age.
 * Headless capture compatible with the pinned Zutty transcript harness.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#define _DEFAULT_SOURCE
#include "terminal.h"
#include "pty.h"
#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <locale.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>

static void hex(const unsigned char *p,size_t n)
{
    for (size_t i=0;i<n;++i) printf("%02x",p[i]);
}
static void osc(void *arg,int cmd,const char *str)
{
    FILE *f=arg;
    fprintf(f,"osc %d ",cmd);
    for (;*str;++str) fprintf(f,"%02x",(unsigned char)*str);
    fputc('\n',f);
}
static void drain(int fd,FILE *out)
{
    unsigned char buf[4096];
    ssize_t n;
    while ((n=read(fd,buf,sizeof buf))>0) assert(fwrite(buf,1,n,out)==(size_t)n);
    assert(n<0 && (errno==EAGAIN || errno==EWOULDBLOCK));
}
static void dump_hex(FILE *f)
{
    rewind(f);
    int ch;
    while ((ch=fgetc(f))!=EOF) printf("%02x",ch);
}
static void copy(FILE *f)
{
    rewind(f);
    int ch;
    while ((ch=fgetc(f))!=EOF) putchar(ch);
}
static int run_child(const char *script)
{
    int master;
    char *args[]={"bash",(char *)script,"-at",NULL};
    pid_t child=pty_spawn(&master,80,24,args);
    assert(child>=0);
    Terminal t;
    assert(terminal_init(&t,9,18,720,432,master,terminal_defaults()));
    bool done=false;
    while (!done) {
        struct pollfd p={master,POLLIN|(terminal_hasPendingWrite(&t)?POLLOUT:0),0};
        int n=poll(&p,1,10000);
        if (n<0 && errno==EINTR) continue;
        if (n<=0) {
            kill(child,SIGKILL);
            fprintf(stderr,"child timed out\n");
            break;
        }
        if (p.revents&POLLOUT) assert(terminal_flushPty(&t));
        if (p.revents&(POLLIN|POLLHUP|POLLERR)) done=!terminal_readPty(&t);
    }
    int status;
    while (waitpid(child,&status,0)<0) assert(errno==EINTR);
    terminal_free(&t);
    close(master);
    return WIFEXITED(status)?WEXITSTATUS(status):1;
}
int main(int argc,char **argv)
{
    assert(argc==3);
    assert(setlocale(LC_ALL,"C.UTF-8"));
    if (!strcmp(argv[2],"child")) return run_child(argv[1]);
    int slave,master=pty_open(&slave);
    assert(master>=0);
    struct termios term;
    assert(tcgetattr(slave,&term)==0);
    cfmakeraw(&term);
    assert(tcsetattr(slave,TCSANOW,&term)==0);
    assert(fcntl(slave,F_SETFL,O_NONBLOCK)==0);
    Terminal t;
    TerminalOptions opts=terminal_defaults();
    /* Keep the reference reset-title fixture stable. */
    opts.title="Zutty";
    assert(terminal_init(&t,9,18,720,432,master,opts));
    FILE *events=tmpfile(),*replies=tmpfile(),*keys=tmpfile();
    assert(events&&replies&&keys);
    t.onOsc=osc;t.userdata=events;
    FILE *input=fopen(argv[1],"rb");
    assert(input);
    unsigned char buf[256];
    size_t n;
    while ((n=fread(buf,1,sizeof buf,input))>0) {
        assert(write(slave,buf,n)==(ssize_t)n);
        struct pollfd p={master,POLLIN,0};
        assert(poll(&p,1,1000)==1);
        assert(terminal_readPty(&t));
        drain(slave,replies);
    }
    assert(!ferror(input));
    fclose(input);
    char *selected=NULL;
    size_t selected_len=0;
    if (!strcmp(argv[2],"selection")) {
        terminal_selectStart(&t,0,0,false);
        terminal_selectUpdate(&t,9*12,0);
        selected=terminal_selectFinish(&t,&selected_len);
    } else if (!strcmp(argv[2],"history")) {
        terminal_pageUp(&t);
    } else if (!strcmp(argv[2],"key_table")) {
        for (int k=Key_Space;k<=Key_Print;++k)
            for (int m=0;m<8;++m) {
                assert(terminal_key(&t,k,m,false,false));
                fprintf(keys,"key %d %d ",k,m);
                ssize_t count;
                while ((count=read(slave,buf,sizeof buf))>0)
                    for (ssize_t i=0;i<count;++i) fprintf(keys,"%02x",buf[i]);
                assert(count<0&&errno==EAGAIN);
                fputc('\n',keys);
            }
    } else if (!strcmp(argv[2],"keys")) {
        assert(terminal_key(&t,Key_Up,Mod_none,false,false));
        assert(terminal_key(&t,Key_F5,Mod_control,false,false));
        terminal_pasteSelection(&t,"hello\nworld");
        drain(slave,replies);
    }
    Screen *s=t.cf;
    Cursor c=s->cursor;
    Rect r=screen_snappedSelection(s);
    printf("grid %d %d history %d\ncursor %d %d %d\n",s->nCols,s->nRows,s->historyRows,c.posX,c.posY,c.style);
    printf("selection Rect{tl=(%d,%d) br=(%d,%d) %s}\nselected ",r.tl.x,r.tl.y,r.br.x,r.br.y,r.rectangular?"rectangular":"regular");
    if (selected) hex((unsigned char*)selected,selected_len);
    free(selected);
    printf("\nreplies ");dump_hex(replies);putchar('\n');
    copy(keys);copy(events);
    for (int y=0;y<s->nRows;++y) {
        const Cell *row=screen_viewRow(s,y);
        for (int x=0;x<s->nCols;) {
            Cell cell=row[x];
            cell.flags&=511;
            int next=x+1;
            for (;next<s->nCols;++next) {
                Cell other=row[next];other.flags&=511;
                if (!cell_equal(cell,other)) break;
            }
            printf("%d*%04x/%06x/%06x/%03x%s",next-x,cell.uc_pt,cell.fg,cell.bg,cell.flags,next==s->nCols?"\n":" ");
            x=next;
        }
    }
    const char *maps_path=getenv("FULLTERM_CAPTURE_MAPS");
    if (maps_path) {
        FILE *maps=fopen("/proc/self/maps","r"), *out=fopen(maps_path,"w");
        assert(maps && out);
        int ch;
        while ((ch=fgetc(maps))!=EOF) assert(fputc(ch,out)!=EOF);
        assert(!ferror(maps));
        fclose(maps);assert(fclose(out)==0);
    }
    fclose(keys);fclose(replies);fclose(events);
    terminal_free(&t);close(slave);close(master);
    return 0;
}
