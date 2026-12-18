/* Copyright (C) 2026 The Silver Age.
 * Fullterm core regression tests. SPDX-License-Identifier: GPL-3.0-or-later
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
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>

static void feed(Terminal *t,const char *s)
{
    terminal_feed(t,(const unsigned char *)s,strlen(s));
    assert(!t->failed);
}
static void init(Terminal *t,int cols,int rows,int history,int fd)
{
    TerminalOptions opts=terminal_defaults();
    opts.saveLines=history;
    assert(terminal_init(t,1,1,cols,rows,fd,opts));
}
static void invariant(const Terminal *t)
{
    const Screen *s=t->cf;
    assert(t->posX>=0 && t->posX<s->nCols && t->posY>=0 && t->posY<s->nRows);
    assert(s->historyRows>=0 && s->historyRows<=s->saveLines);
    assert(s->viewOffset>=0 && s->viewOffset<=s->historyRows);
    for (int y=0;y<s->nRows;++y) {
        const Cell *r=screen_viewRow(s,y);
        for (int x=0;x<s->nCols;++x) {
            if (r[x].flags&CELL_WIDE) assert(x+1<s->nCols && (r[x+1].flags&CELL_CONT));
            if (r[x].flags&CELL_CONT) assert(x>0 && (r[x-1].flags&CELL_WIDE));
        }
    }
}
static void screens(void)
{
    assert(sizeof(Cell)==12);
    Terminal t;
    for (int history=0;history<=3;history+=3) {
        init(&t,5,3,history,-1);
        feed(&t,"0\r\n1\r\n2\r\n3\r\n4\r\n5\r\n6");
        assert(t.cf->historyRows==history);
        assert(screen_viewRow(t.cf,0)[0].uc_pt=='4');
        terminal_mouseWheelUp(&t);
        assert(screen_viewRow(t.cf,0)[0].uc_pt==(history?'1':'4'));
        feed(&t,"\r\n7");
        assert(t.cf->viewOffset==0);
        assert(screen_viewRow(t.cf,0)[0].uc_pt=='5');
        feed(&t,"\x1b[1;2r\x1b[2;1H8\r\n9");
        assert(screen_viewRow(t.cf,2)[0].uc_pt=='7');
        feed(&t,"\x1b[r\x1b[?1049hALT");
        assert(t.cf==&t.frame_alt && t.cf->historyRows==0);
        assert(terminal_resize(&t,4,2));
        feed(&t,"\x1b[?1049l");
        assert(t.cf==&t.frame_pri && t.cf->nCols==4 && t.cf->nRows==2);
        invariant(&t);
        assert(terminal_resize(&t,8,5));
        invariant(&t);
        terminal_free(&t);
    }
    init(&t,5,4,3,-1);
    feed(&t,"0\r\n1\r\n2\r\n3");
    assert(terminal_resize(&t,5,2));
    assert(t.cf->historyRows==2 && screen_viewRow(t.cf,0)[0].uc_pt=='2');
    assert(terminal_resize(&t,5,4));
    assert(t.cf->historyRows==0 && screen_viewRow(t.cf,0)[0].uc_pt=='0');
    assert(screen_viewRow(t.cf,3)[0].uc_pt=='3');
    terminal_free(&t);
    init(&t,6,4,3,-1);
    screen_resetDamage(t.cf);
    feed(&t,"A");
    assert(t.cf->damageStart==0 && t.cf->damageEnd==1);
    feed(&t,"\r");
    terminal_selectStart(&t,0,0,false);
    terminal_selectUpdate(&t,1,0);
    size_t selection_len;
    char *selection=terminal_selectFinish(&t,&selection_len);
    assert(selection && selection_len==1 && *selection=='A');
    free(selection);
    feed(&t,"X\r");
    assert(rect_null(t.cf->selection));
    feed(&t,"界abc\r\x1b[@");
    assert(screen_viewRow(t.cf,0)[1].flags&CELL_WIDE);
    invariant(&t);
    feed(&t,"\x1b[2G\x1b[P");
    invariant(&t);
    feed(&t,"\x1b[1;1H界界\x1b[2G\x1b[X");
    invariant(&t);
    feed(&t,"\x1b[1;1H界");
    assert(terminal_resize(&t,1,1));
    invariant(&t);
    assert(!(screen_viewRow(t.cf,0)[0].flags&(CELL_WIDE|CELL_CONT)));
    feed(&t,"界界界");
    invariant(&t);
    terminal_free(&t);
}

static void screen_transitions(void)
{
    Terminal t;
    init(&t,5,3,3,-1);
    feed(&t,"0\r\n1\r\n2\r\n3\033[?1049hALT");
    assert(terminal_resize(&t,5,2));
    feed(&t,"\033[?1049l");
    assert(t.posY==1 && t.cf->historyRows==2 && screen_viewRow(t.cf,1)[0].uc_pt=='3');
    feed(&t,"\033[?1049h");
    assert(terminal_resize(&t,5,3));
    feed(&t,"\033[?1049l");
    assert(t.posY==2 && t.cf->historyRows==1 && screen_viewRow(t.cf,2)[0].uc_pt=='3');
    /* Full-screen reverse index moves the ring back, as in vtscript. */
    feed(&t,"\033[H\033M");
    assert(t.cf->historyRows==0);
    assert(screen_viewRow(t.cf,0)[0].uc_pt==' ' && screen_viewRow(t.cf,1)[0].uc_pt=='1');

    feed(&t,"\033[S\033[2;3r\033[?1049h\033c\0338");
    assert(t.cf==&t.frame_pri && !t.cf->historyRows && !t.cf->margins);
    assert(t.posX==0 && t.posY==0 && screen_viewRow(t.cf,1)[0].uc_pt==' ');
    feed(&t,"界");
    terminal_selectStart(&t,1,0,false);
    terminal_selectUpdate(&t,2,0);
    size_t len;
    char *s=terminal_selectFinish(&t,&len);
    assert(s && len==3 && !strcmp(s,"界"));
    free(s);
    feed(&t,"\033[?69h\033[2;4s\033[!p0\r\n1\r\n2\r\n3");
    assert(!t.horizMarginMode && t.cf->historyRows==1);
    /* A fixed status row is outside the scrolling region. */
    terminal_selectStart(&t,0,2,false);
    terminal_selectUpdate(&t,1,2);
    feed(&t,"\033[1;2r\033[S");
    s=terminal_selectFinish(&t,&len);
    assert(s && len==1 && *s=='3' && t.cf->selection.tl.y==2);
    free(s);
    terminal_free(&t);
}

static void parser(void)
{
    Terminal t;
    init(&t,16,6,5,-1);
    feed(&t,"\x1b[38;2;");
    feed(&t,"1;2;3mA\x1b[0m\x1b[38;2;1;2mB");
    assert(screen_viewRow(t.cf,0)[0].fg==0x010203);
    assert(screen_viewRow(t.cf,0)[1].fg==0xffffff);
    feed(&t,"\x1b[48;5;0mC\x1b[49mD");
    assert(!(screen_viewRow(t.cf,0)[2].flags&CELL_DEFAULT_BG));
    assert(screen_viewRow(t.cf,0)[3].flags&CELL_DEFAULT_BG);
    feed(&t,"\x1b[");
    for (int i=0;i<31;++i) feed(&t,"0;");
    feed(&t,"31;32;33;999999999999999999mE");
    assert(screen_viewRow(t.cf,0)[4].fg==0xcd0000);
    feed(&t,"\x1b[6");
    feed(&t,"n");
    assert(t.writeLen && !memcmp(t.writeBuf,"\x1b[1;6R",6));
    feed(&t,"\x1b]4;1;?\x1b\\\x1bP$q\"p\x1b\\");
    assert(t.writeLen>6);
    feed(&t,"\xe7");
    feed(&t,"\x95\x8c");
    invariant(&t);
    feed(&t,"\x1b[?1049;2004h");
    assert(t.altScreenBufferMode && t.bracketedPasteMode);
    terminal_pasteSelection(&t,"a\x1b\nb");
    assert(!memcmp(t.writeBuf+t.writeLen-15,"\x1b[200~a\rb\x1b[201~",15));
    feed(&t,"\x1b[?1049;2004l");
    assert(!t.altScreenBufferMode && !t.bracketedPasteMode);
    size_t before=t.writeLen;
    feed(&t,"\033]10oops;?\a\033]4;1;?");
    for (int i=0;i<4096;++i) feed(&t,"x");
    feed(&t,"\033\\\033P$q");
    for (int i=0;i<4096;++i) feed(&t,"x");
    feed(&t,"\033\\");
    assert(t.writeLen==before);
    feed(&t,"\xe7\033cA");
    assert(t.posX==1 && screen_viewRow(t.cf,0)[0].uc_pt=='A');
    terminal_free(&t);
}

static uint32_t rng=1;
static unsigned next(void) {rng=rng*1664525u+1013904223u;return rng;}
static void malformed(void)
{
    Terminal t;
    init(&t,20,10,7,-1);
    const char *commands[]={"界","\x1b[2@", "\x1b[3P", "\x1b[2X",
        "\x1b[3;6r","\x1b[r","\x1b[?69h","\x1b[3;8s","\x1b[?69l",
        "\x1b[?7l","\x1b[?7h","\x1b[?1049h","\x1b[?1049l",
        "\x1b[?2l","\x1b<","\x1b[4h","\x1b[4l","\x1b[2J",
        "\x1b[3L","\x1b[5M","\x1b[2S","\x1b[3T","\x1b[99999;99999H",
        "\x1b[1;1H","\x1b[?6h","\x1b[?6l","\x1b[38;2m","\x1b[48;2;1m",
        "\x1b[2;4H","\x1b[>4;2m","\x1b]4;99999999999999999;?\a",
        "\x1b[3'~","\x1b[2'}","\r\n","\x1b[3 b","\x1b[1K","\x1b" "c"};
    for (int i=0;i<10000;++i) {
        if (i%11==0) {
            int cols=1+(next()>>16)%40,rows=1+(next()>>16)%20;
            assert(terminal_resize(&t,cols,rows));
        } else if (i%3==0) {
            unsigned char bytes[16];
            for (size_t j=0;j<sizeof bytes;++j) bytes[j]=next()>>24;
            terminal_feed(&t,bytes,sizeof bytes);
        } else {
            const char *cmd=commands[(next()>>16)%(sizeof commands/sizeof *commands)];
            for (;*cmd;++cmd) terminal_feed(&t,(const unsigned char *)cmd,1);
        }
        assert(!t.failed);
        invariant(&t);
    }
    terminal_free(&t);
}
static void child_status(pid_t child,int expected)
{
    int status;
    while (waitpid(child,&status,0)<0) assert(errno==EINTR);
    assert(WIFEXITED(status)&&WEXITSTATUS(status)==expected);
}
static void interrupted(int sig) {(void)sig;}
static void partial_replies(void)
{
    Terminal t;
    init(&t,5,5,0,-1);
    size_t limit=1024*1024;
    char *data=calloc(limit,1);
    assert(data && terminal_write(&t,data,limit,false));
    free(data);
    int fds[2];
    assert(pipe(fds)==0 && fcntl(fds[1],F_SETFL,O_NONBLOCK)==0);
    t.ptyFd=fds[1];
    assert(terminal_flushPty(&t));
    size_t pending=t.writeLen-t.writePos;
    assert(pending>0 && pending<=limit-4);
    feed(&t,"\033[5n");
    assert(t.writeLen-t.writePos==pending+4 && !memcmp(t.writeBuf+t.writeLen-4,"\033[0n",4));
    close(fds[0]); close(fds[1]);
    terminal_free(&t);
}

static void pty_tests(const char *self)
{
    partial_replies();
    int fd;
    char *exit_args[]={"sh","-c","exit 7",NULL};
    pid_t child=pty_spawn(&fd,80,24,exit_args);
    assert(child>0);
    Terminal t;
    init(&t,80,24,2,fd);
    struct pollfd p={fd,POLLIN,0};
    assert(poll(&p,1,3000)>0);
    assert(!terminal_readPty(&t));
    int status;
    pid_t reaped;
    while ((reaped=pty_reap(child,&status))==0) usleep(1000);
    assert(reaped==child && WIFEXITED(status) && WEXITSTATUS(status)==7);
    close(fd);terminal_free(&t);

    int pipefd[2];
    assert(pipe(pipefd)==0);
    init(&t,5,5,0,pipefd[0]);
    assert(fcntl(pipefd[0],F_SETFL,0)==0);
    struct sigaction sa={.sa_handler=interrupted};
    sigemptyset(&sa.sa_mask);
    assert(sigaction(SIGALRM,&sa,NULL)==0);
    alarm(1);
    assert(terminal_readPty(&t)&&errno==EINTR);
    close(pipefd[0]);close(pipefd[1]);terminal_free(&t);

    char *args[]={(char *)self,"echo-child",NULL};
    child=pty_spawn(&fd,80,24,args);
    assert(child>0);
    init(&t,80,24,2,fd);
    p=(struct pollfd){fd,POLLIN,0};
    assert(poll(&p,1,3000)>0 && terminal_readPty(&t));
    assert(screen_viewRow(t.cf,0)[0].uc_pt=='R');
    size_t len=512*1024;
    char *paste=malloc(len+1);
    assert(paste);
    memset(paste,'p',len);paste[len]=0;
    terminal_pasteSelection(&t,paste);
    free(paste);
    assert(terminal_hasPendingWrite(&t));
    /* Replies share the same queue and must follow the complete paste. */
    feed(&t,"\x1b[5n");
    bool resized=false;
    for (;;) {
        p=(struct pollfd){fd,POLLIN|(terminal_hasPendingWrite(&t)?POLLOUT:0),0};
        assert(poll(&p,1,5000)>0);
        if (p.revents&POLLOUT) assert(terminal_flushPty(&t));
        if (p.revents&(POLLIN|POLLHUP|POLLERR)) {
            if (!terminal_readPty(&t)) break;
            if (!resized) {
                assert(terminal_resize(&t,41,13));
                resized=true;
            }
        }
    }
    assert(resized && !terminal_hasPendingWrite(&t));
    child_status(child,0);
    close(fd);terminal_free(&t);
}
static int echo_child(void)
{
    struct termios attr;
    assert(tcgetattr(0,&attr)==0);
    cfmakeraw(&attr);
    assert(tcsetattr(0,TCSANOW,&attr)==0);
    assert(write(1,"R",1)==1);
    size_t remaining=512*1024;
    while (remaining) {
        char buf[4096];
        ssize_t n=read(0,buf,remaining<sizeof buf?remaining:sizeof buf);
        if (n<0&&errno==EINTR) continue;
        assert(n>0);
        for (ssize_t i=0;i<n;++i) assert(buf[i]=='p');
        remaining-=n;
        size_t written=0;
        while (written<(size_t)n) {
            ssize_t m=write(1,buf+written,n-written);
            if (m<0&&errno==EINTR) continue;
            assert(m>0);
            written+=m;
        }
    }
    char reply[4];
    size_t got=0;
    while (got<sizeof reply) {
        ssize_t n=read(0,reply+got,sizeof reply-got);
        if (n<0&&errno==EINTR) continue;
        assert(n>0);got+=n;
    }
    assert(!memcmp(reply,"\x1b[0n",4));
    struct winsize size;
    assert(ioctl(0,TIOCGWINSZ,&size)==0 && size.ws_col==41 && size.ws_row==13);
    assert(!strcmp(getenv("TERM"),"xterm-256color"));
    assert(!strcmp(getenv("COLORTERM"),"truecolor"));
    return 0;
}
int main(int argc,char **argv)
{
    if (argc==2) return echo_child();
    assert(setlocale(LC_ALL,"C.UTF-8"));
    screens();screen_transitions();parser();malformed();pty_tests(argv[0]);
    puts("Core screen, parser, malformed/resize and PTY checks passed");
    return 0;
}
