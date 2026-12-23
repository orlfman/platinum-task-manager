// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later
// In the guest only, hold the first STATFS after FUSE has taken it.
#define _GNU_SOURCE
#include <dlfcn.h>
#include <unistd.h>
#include <linux/fuse.h>
#include <fcntl.h>
#include <stdio.h>
ssize_t read(int fd, void *data, size_t size) {
    ssize_t (*realread)(int, void *, size_t) = dlsym(RTLD_NEXT,"read");
    ssize_t n=realread(fd,data,size);
    if(n>= (ssize_t)sizeof(struct fuse_in_header)){
        struct fuse_in_header *h=data;
        if(h->len==n && h->opcode==FUSE_STATFS && access("/work/hold",F_OK)==0) {
            int log=open("/work/taken",O_CREAT|O_WRONLY|O_APPEND,0644);
            dprintf(log,"STATFS accepted from pid=%u\n",h->pid);
            close(log);
            while(access("/work/hold",F_OK)==0) usleep(5000);
        }
    }
    return n;
}
