/*
 * Copyright (c) 2022, 2023 Antti Tiihala
 *
 * Permission to use, copy, modify, and/or distribute this software for any
 * purpose with or without fee is hereby granted, provided that the above
 * copyright notice and this permission notice appear in all copies.
 *
 * THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
 * WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
 * MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR
 * ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
 * WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER IN AN
 * ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF
 * OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
 *
 * unistd.h
 *      Standard symbolic constants and types
 */

#ifndef __DANCY_UNISTD_H
#define __DANCY_UNISTD_H

#include <__dancy/core.h>
#include <__dancy/seek.h>
#include <__dancy/ssize.h>

#include <stdint.h>

__Dancy_Header_Begin

#ifndef __DANCY_TYPEDEF_OFF_T
#define __DANCY_TYPEDEF_OFF_T
typedef __dancy_off_t off_t;
#endif

#ifndef __DANCY_TYPEDEF_PID_T
#define __DANCY_TYPEDEF_PID_T
typedef __dancy_pid_t pid_t;
#endif

#ifndef __DANCY_TYPEDEF_UID_T
#define __DANCY_TYPEDEF_UID_T
typedef __dancy_uid_t uid_t;
#endif

#ifndef __DANCY_TYPEDEF_GID_T
#define __DANCY_TYPEDEF_GID_T
typedef __dancy_gid_t gid_t;
#endif

#undef STDIN_FILENO
#undef STDOUT_FILENO
#undef STDERR_FILENO

#define STDIN_FILENO 0
#define STDOUT_FILENO 1
#define STDERR_FILENO 2

#define _POSIX_VERSION 200809L

int close(int fd);

int fsync(int fd);
off_t lseek(int fd, off_t offset, int whence);

ssize_t read(int fd, void *buffer, size_t size);
ssize_t write(int fd, const void *buffer, size_t size);

int chdir(const char *path);
int rmdir(const char *path);
int unlink(const char *path);

ssize_t readlink(const char *path, char *buffer, size_t size);
int symlink(const char *path1, const char *path2);

int dup(int fd);
int dup2(int fd, int new_fd);
int pipe(int fd[2]);

int ftruncate(int fd, off_t length);
int truncate(const char *path, off_t length);

pid_t getpgid(pid_t pid);
pid_t getpgrp(void);
pid_t getpid(void);
pid_t getppid(void);
pid_t getsid(pid_t pid);

uid_t getuid(void);
uid_t geteuid(void);
gid_t getgid(void);
gid_t getegid(void);

int setuid(uid_t uid);
int seteuid(uid_t uid);
int setgid(gid_t gid);
int setegid(gid_t gid);

int setpgid(pid_t pid, pid_t pgid);

pid_t tcgetpgrp(int fd);
int tcsetpgrp(int fd, pid_t pgrp);

void _exit(int status);
char *getcwd(char *buffer, size_t size);
int isatty(int fd);

pid_t fork(void);
int getpagesize(void);
int gethostname(char *name, size_t size);

extern char *optarg;
extern int opterr;
extern int optind;
extern int optopt;
int getopt(int argc, char *const argv[], const char *optstring);

unsigned int alarm(unsigned int seconds);
unsigned int sleep(unsigned int seconds);

int execl(const char *path, const char *arg0, ...);
int execle(const char *path, const char *arg0, ...);
int execlp(const char *file, const char *arg0, ...);

int execv(const char *path, char *const argv[]);
int execve(const char *path, char *const argv[], char *const envp[]);
int execvp(const char *file, char *const argv[]);

int fexecve(int fd, char *const argv[], char *const envp[]);

#define _PC_NAME_MAX 1001
#define _PC_PATH_MAX 1002

long fpathconf(int fd, int name);
long pathconf(const char *path, int name);

#define F_OK 0
#define R_OK 4
#define W_OK 2
#define X_OK 1

int access(const char *path, int mode);

char *ttyname(int fd);
int ttyname_r(int fd, char *name, size_t size);

__Dancy_Header_End

#endif
