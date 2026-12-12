#include "../src/PackageCleanup.h"
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>

static void createFile(const char *name){
    int fd=open(name,O_WRONLY|O_CREAT|O_EXCL,0600);
    assert(fd>=0);
    close(fd);
}
int main(void){
    char dir[]="/tmp/lcu-test-XXXXXX";
    assert(mkdtemp(dir));
    assert(chdir(dir)==0);
    const char *owned="LCUpdater-12345678-ABCD-4BCD-8ABC-123456789ABC.ipa";
    const char *linkName="LCUpdater-12345678-ABCD-4BCD-9ABC-123456789ABC.ipa";
    const char *folder="LCUpdater-12345678-ABCD-4BCD-AABC-123456789ABC.ipa";
    const char *manual="Coop.ipa";
    assert(LCUOwnedPackage(owned));
    assert(!LCUOwnedPackage("LCUpdater-123.ipa"));
    assert(!LCUOwnedPackage("LCUpdater-12345678-ABCD-4BCD-8ABC-123456789ABC.ipa.bak"));
    assert(!LCUOwnedPackage("LCUpdater-12345678-ABCD-4BCD-8ABC-123456789AB/.ipa"));
    createFile(owned);
    createFile(manual);
    assert(symlink(manual,linkName)==0);
    assert(mkdir(folder,0700)==0);
    assert(symlink(".","alias")==0);
    struct timespec later={time(NULL)+60,0};
    assert(LCUPurgePackages(".",(struct timespec){0,0})==0);
    assert(LCUPurgePackages("alias",later)==0);
    assert(link(owned,"hardlink")==0);
    assert(LCUPurgePackages(".",later)==0);
    assert(unlink("hardlink")==0);
    assert(LCUPurgePackages(".",later)==1);
    assert(access(owned,F_OK)!=0);
    assert(LCUPurgePackages(".",later)==0);
    assert(unlink(linkName)==0&&unlink(manual)==0&&unlink("alias")==0);
    assert(rmdir(folder)==0);
    assert(chdir("/")==0&&rmdir(dir)==0);
    return 0;
}
