#import <Foundation/Foundation.h>
#import <assert.h>
#import "../src/ModuleFiles.h"

static NSDictionary *row(NSURL *folder,NSString *name){
    for(NSDictionary *m in LCUScanModules(folder))if([m[@"name"] isEqual:name])return m;
    return nil;
}

int main(void){@autoreleasepool {
    NSFileManager *fm=NSFileManager.defaultManager;
    NSURL *dir=[fm.temporaryDirectory URLByAppendingPathComponent:NSUUID.UUID.UUIDString isDirectory:YES];
    assert(!LCUScanModules(dir));
    assert([fm createDirectoryAtURL:dir withIntermediateDirectories:NO attributes:nil error:NULL]);
    // Minimal parseable module metadata; never load or sign the fixture.
    struct {struct mach_header_64 h;struct uuid_command u;struct version_min_command os;} fixture={
        .h={.magic=MH_MAGIC_64,.cputype=CPU_TYPE_ARM64,.cpusubtype=CPU_SUBTYPE_ARM64_ALL,.filetype=MH_DYLIB,.ncmds=2,.sizeofcmds=sizeof(fixture.u)+sizeof(fixture.os)},
        .u={.cmd=LC_UUID,.cmdsize=sizeof(fixture.u)},.os={.cmd=LC_VERSION_MIN_IPHONEOS,.cmdsize=sizeof(fixture.os),.version=1<<16}};
    NSData *data=[NSData dataWithBytes:&fixture length:sizeof(fixture)];
    NSURL *enabled=[dir URLByAppendingPathComponent:@"Test.dylib"],*disabled=[dir URLByAppendingPathComponent:@"Test.dylib.disabled"];
    assert([data writeToURL:enabled atomically:YES]);
    assert([data writeToURL:[dir URLByAppendingPathComponent:@"TweakLoader.dylib"] atomically:YES]);
    assert([fm createDirectoryAtURL:[dir URLByAppendingPathComponent:@"Folder"] withIntermediateDirectories:NO attributes:nil error:NULL]);
    assert([fm createSymbolicLinkAtURL:[dir URLByAppendingPathComponent:@"link.dylib"] withDestinationURL:enabled error:NULL]);
    assert(LCUScanModules(dir).count==4);
    assert(row(dir,@"Folder")[@"kind"] && row(dir,@"link.dylib")[@"kind"]);
    assert(!LCUToggleTarget(dir,row(dir,@"TweakLoader.dylib"),NO));
    NSDictionary *m=row(dir,@"Test.dylib");
    assert([m[@"uuid"] length]);
    assert([LCUToggleTarget(dir,m,NO) isEqual:disabled]);
    assert([fm moveItemAtURL:enabled toURL:disabled error:NULL]); // native action
    assert(!LCUToggleTarget(dir,m,NO));
    assert([LCUToggleTarget(dir,row(dir,@"Test.dylib.disabled"),YES) isEqual:enabled]);
    assert([fm moveItemAtURL:disabled toURL:enabled error:NULL]);
    NSData *other=[@"different bytes" dataUsingEncoding:NSUTF8StringEncoding];
    assert([other writeToURL:disabled atomically:YES]);
    assert(!LCUToggleTarget(dir,m,NO));
    assert([[NSData dataWithContentsOfURL:disabled] isEqual:other]);
    assert([fm removeItemAtURL:disabled error:NULL]);
    assert([other writeToURL:enabled atomically:YES]);
    assert(!LCUToggleTarget(dir,m,NO));
    assert([fm removeItemAtURL:dir error:NULL]);
    return 0;
}}
