/* Copyright (C) 2026 The Silver Age.
 * Derived from Zutty, Copyright (C) 2020 Tom Szilagyi.
 * Inspired by Advanced Programming in the UNIX Environment, 3rd edition.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#define _XOPEN_SOURCE 700
#define _DEFAULT_SOURCE
#include "pty.h"
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <pwd.h>
#include <sys/wait.h>
#include <stdint.h>
#include <stdlib.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>

int pty_open(int *slave)
{
    int fd=posix_openpt(O_RDWR|O_NOCTTY|O_CLOEXEC);
    if (fd<0) return -1;
    char *name;
    if (grantpt(fd)<0 || unlockpt(fd)<0 || !(name=ptsname(fd)) ||
        (*slave=open(name,O_RDWR|O_NOCTTY|O_CLOEXEC))<0) {
        int error=errno;
        close(fd);
        errno=error;
        return -1;
    }
    return fd;
}
bool pty_resize(int fd,int cols,int rows)
{
    if (fd<0) return true;
    if (cols<1 || rows<1 || cols>UINT16_MAX || rows>UINT16_MAX) {
        errno=EINVAL;
        return false;
    }
    struct winsize size={.ws_col=cols,.ws_row=rows};
    return ioctl(fd,TIOCSWINSZ,&size)==0;
}
pid_t pty_spawn(int *master,int cols,int rows,char *const argv[])
{
    int slave;
    int fd=pty_open(&slave);
    if (fd<0) return -1;
    if (!pty_resize(slave,cols,rows)) {
        int error=errno;
        close(slave); close(fd); errno=error;
        return -1;
    }
    pid_t pid=fork();
    if (pid==0) {
        close(fd);
        if (setsid()<0 || ioctl(slave,TIOCSCTTY,0)<0) _exit(126);
        struct termios term;
        if (tcgetattr(slave,&term)<0) _exit(126);
#ifdef IUTF8
        term.c_iflag|=IUTF8;
#endif
        if (tcsetattr(slave,TCSANOW,&term)<0) _exit(126);
        for (int i=0;i<3;++i) {
            if (dup2(slave,i)<0 || fcntl(i,F_SETFD,0)<0) _exit(126);
        }
        if (slave>2) close(slave);
        sigset_t mask;
        sigemptyset(&mask);
        sigprocmask(SIG_SETMASK,&mask,NULL);
        signal(SIGPIPE,SIG_DFL);
        signal(SIGINT,SIG_DFL);
        signal(SIGQUIT,SIG_DFL);
        signal(SIGHUP,SIG_DFL);
        signal(SIGCHLD,SIG_DFL);
        if (setenv("TERM","xterm-256color",1)<0 ||
            setenv("COLORTERM","truecolor",1)<0) _exit(126);
        if (argv && argv[0]) execvp(argv[0],argv);
        else {
            const char *shell=getenv("SHELL");
            if (!shell || !*shell || access(shell,X_OK)<0) {
                struct passwd *pw=getpwuid(getuid());
                shell=pw?pw->pw_shell:NULL;
            }
            if (!shell || !*shell || access(shell,X_OK)<0) shell="/bin/sh";
            execlp(shell,shell,(char *)NULL);
        }
        _exit(127);
    }
    int error=errno;
    close(slave);
    if (pid<0) {close(fd);errno=error;return -1;}
    *master=fd;
    return pid;
}

/* Check the specific child from the event loop; a PTY may remain open in
 * another process after the shell has exited. */
pid_t pty_reap(pid_t child, int *status)
{
    pid_t result;
    do result=waitpid(child,status,WNOHANG);
    while (result<0 && errno==EINTR);
    return result;
}
