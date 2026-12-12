#pragma once
#include "PackageNames.h"
#include <fcntl.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/stat.h>
#include <time.h>

// Only regular files directly inside this directory, untouched since launch.
static unsigned LCUPurgePackages(const char *path,struct timespec cutoff){
    int fd=open(path,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
    if(fd<0)return 0;
    DIR *directory=fdopendir(fd);
    if(!directory){close(fd);return 0;}
    unsigned removed=0;
    struct dirent *entry;
    while((entry=readdir(directory))){
        const char *name=entry->d_name;
        if(!LCUOwnedPackage(name))continue;
        struct stat st;
        if(fstatat(fd,name,&st,AT_SYMLINK_NOFOLLOW)||!S_ISREG(st.st_mode)||st.st_nlink!=1)continue;
        struct timespec changed=st.st_ctimespec;
        if(changed.tv_sec>cutoff.tv_sec||(changed.tv_sec==cutoff.tv_sec&&changed.tv_nsec>=cutoff.tv_nsec))continue;
        if(unlinkat(fd,name,0)==0)removed++;
    }
    closedir(directory);
    return removed;
}
