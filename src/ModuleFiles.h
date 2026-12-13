#import <CommonCrypto/CommonDigest.h>
#import <mach-o/loader.h>
#import <sys/stat.h>
#import <stdio.h>
#import <errno.h>
#import "ModuleCommands.h"

@protocol LCUModuleSigner
+(NSProgress *)signFilesWithURLs:(NSArray *)urls completionHandler:(void (^)(BOOL,NSError *))handler;
+(NSProgress *)signFilesWithZSignWithURLs:(NSArray *)urls completionHandler:(void (^)(BOOL,NSError *))handler;
@end

static SEL LCUSigningSelector(Class cls){
    SEL current=@selector(signFilesWithURLs:completionHandler:);
    SEL legacy=@selector(signFilesWithZSignWithURLs:completionHandler:);
    if([cls respondsToSelector:current])return current;
    return [cls respondsToSelector:legacy]?legacy:NULL;
}

static NSString *LCUHash(NSData *data){
    if(!data.length||data.length>64*1024*1024)return nil;
    unsigned char digest[CC_SHA256_DIGEST_LENGTH];
    CC_SHA256(data.bytes,(CC_LONG)data.length,digest);
    NSMutableString *result=[NSMutableString new];
    for(unsigned i=0;i<sizeof(digest);i++)[result appendFormat:@"%02x",digest[i]];
    return result;
}
static NSData *LCUModuleData(NSURL *file){
    struct stat st;
    if(!file.isFileURL||lstat(file.fileSystemRepresentation,&st)||!S_ISREG(st.st_mode)||st.st_size<=0||st.st_size>64*1024*1024)return nil;
    return [NSData dataWithContentsOfURL:file options:NSDataReadingMappedIfSafe error:NULL];
}
// Only thin arm64 device libraries. Never load a downloaded image to inspect it.
static NSDictionary *LCUReadInfo(NSData *data,NSString **reason){
    if(reason)*reason=data?@"文件头不完整":@"读取失败或超过 64 MB";
    if(data.length<sizeof(struct mach_header_64))return nil;
    const uint8_t *bytes=data.bytes;
    const struct mach_header_64 *h=data.bytes;
    if(reason)*reason=@"需要独立 arm64 动态库";
    if(h->magic!=MH_MAGIC_64||h->cputype!=CPU_TYPE_ARM64||(h->cpusubtype&~CPU_SUBTYPE_MASK)!=CPU_SUBTYPE_ARM64_ALL||h->filetype!=MH_DYLIB||h->sizeofcmds>data.length-sizeof(*h))return nil;
    NSUInteger off=sizeof(*h),end=off+h->sizeofcmds;
    NSString *uuid=nil;
    uint32_t minOS=0,current=0;
    BOOL signature=NO;
    if(reason)*reason=@"模块加载记录异常";
    for(uint32_t i=0;i<h->ncmds;i++){
        if(end-off<sizeof(struct load_command))return nil;
        const struct load_command *cmd=(const void *)(bytes+off);
        if(!LCUValidCommand(bytes+off,cmd->cmd,cmd->cmdsize,(uint32_t)(end-off)))return nil;
        if(cmd->cmd==LC_UUID&&cmd->cmdsize>=sizeof(struct uuid_command)){
            const struct uuid_command *u=(const void *)cmd;
            uuid=[[[[NSUUID alloc] initWithUUIDBytes:u->uuid] UUIDString] lowercaseString];
        }else if(cmd->cmd==LC_BUILD_VERSION&&cmd->cmdsize>=sizeof(struct build_version_command)){
            const struct build_version_command *b=(const void *)cmd;
            if(b->platform!=PLATFORM_IOS){if(reason)*reason=@"非 iOS 真机模块";return nil;}
            minOS=b->minos;
        }else if(cmd->cmd==LC_VERSION_MIN_IPHONEOS&&cmd->cmdsize>=sizeof(struct version_min_command)){
            minOS=((const struct version_min_command *)cmd)->version;
        }else if(cmd->cmd==LC_ID_DYLIB&&cmd->cmdsize>=sizeof(struct dylib_command)){
            current=((const struct dylib_command *)cmd)->dylib.current_version;
        }else if(cmd->cmd==LC_CODE_SIGNATURE&&cmd->cmdsize>=sizeof(struct linkedit_data_command)){
            const struct linkedit_data_command *c=(const void *)cmd;
            signature=c->datasize>=12&&c->dataoff>=end&&c->dataoff<=data.length&&c->datasize<=data.length-c->dataoff&&
                !memcmp(bytes+c->dataoff,"\xfa\xde\x0c\xc0",4);
        }
        off+=cmd->cmdsize;
    }
    if(!uuid||!minOS||off!=end){if(reason)*reason=!uuid?@"缺少 UUID":@"系统版本或记录长度异常";return nil;}
    NSOperatingSystemVersion required={minOS>>16,(minOS>>8)&255,minOS&255};
    if(![NSProcessInfo.processInfo isOperatingSystemAtLeastVersion:required]){if(reason)*reason=@"需要更高 iOS 版本";return nil;}
    if(reason)*reason=nil;
    return @{@"uuid":uuid,@"signed":@(signature),@"version":[NSString stringWithFormat:@"%u.%u.%u",current>>16,(current>>8)&255,current&255]};
}
static NSDictionary *LCUInspect(NSData *data){return LCUReadInfo(data,NULL);}
static NSURL *LCUModuleStore(void){
    NSURL *base=[NSFileManager.defaultManager URLsForDirectory:NSApplicationSupportDirectory inDomains:NSUserDomainMask].firstObject;
    return [base URLByAppendingPathComponent:@"LCAppUpdater/Modules" isDirectory:YES];
}
static NSURL *LCUModuleFolder(void){
    NSURL *doc=[NSFileManager.defaultManager URLsForDirectory:NSDocumentDirectory inDomains:NSUserDomainMask].lastObject;
    return [doc URLByAppendingPathComponent:@"Tweaks" isDirectory:YES];
}
static NSString *LCUClassicName(NSString *name){
    return [name hasSuffix:@".disabled"]?name.stringByDeletingPathExtension:name;
}
static NSString *LCUModuleKey(NSString *name){
    return LCUHash([LCUClassicName(name) dataUsingEncoding:NSUTF8StringEncoding]);
}
static NSURL *LCUBackup(NSString *name,NSString *hash){
    return [[LCUModuleStore() URLByAppendingPathComponent:LCUModuleKey(name)] URLByAppendingPathComponent:[hash stringByAppendingString:@".backup"]];
}
static NSString *LCUBindingKey(NSString *uuid){return [@"LCU.binding." stringByAppendingString:uuid];}
static NSDictionary *LCUBinding(NSDictionary *info,NSString *name){
    if(!info)return nil;
    NSString *uuid=info[@"uuid"];
    NSDictionary *saved=[NSUserDefaults.standardUserDefaults dictionaryForKey:LCUBindingKey(uuid)];
    if(saved)return saved;
    NSDictionary *known=@{@"226da2cc-1626-30cb-a9ba-797e17dc746f":@"0.1.3",@"0c9109cd-cfc6-3048-882e-213c590e6e6a":@"0.1.0",@"d41698cb-cd3a-3b9a-b215-34b8c6038b3a":@"0.1.1",@"550f908e-d4d3-3a00-a331-144ca72c737a":@"0.1.2"};
    if(known[uuid])return @{@"source":@"DeraDream/LCAppUpdater",@"version":known[uuid]};
    if([uuid isEqual:@"c8e44788-2548-3450-8933-4fdc04d8c0fd"])return @{@"source":@"Kan9e/LCGridLayout",@"version":@"0.0.6"};
    if([LCUClassicName(name) isEqual:@"LCAppUpdater.dylib"]&&![info[@"version"] isEqual:@"0.0.0"])
        return @{@"source":@"DeraDream/LCAppUpdater",@"version":info[@"version"]};
    return nil;
}
// Preflight only. The host's switch must perform the move and update its SwiftUI @State.
static NSURL *LCUToggleTarget(NSURL *folder,NSDictionary *module,BOOL enabled){
    NSString *name=module[@"name"],*base=LCUClassicName(name);
    if(![module[@"uuid"] length]||![name isEqual:name.lastPathComponent]||[base hasPrefix:@"."]||
       ![base.pathExtension.lowercaseString isEqual:@"dylib"]||[base.lowercaseString isEqual:@"tweakloader.dylib"]||
       enabled!=[name hasSuffix:@".disabled"])return nil;
    NSURL *file=[folder URLByAppendingPathComponent:name];
    if(![file isEqual:module[@"file"]]||![LCUHash(LCUModuleData(file)) isEqual:module[@"hash"]])return nil;
    NSURL *target=[folder URLByAppendingPathComponent:enabled?base:[base stringByAppendingString:@".disabled"]];
    struct stat st;
    return lstat(target.fileSystemRepresentation,&st)<0&&errno==ENOENT?target:nil;
}
static NSArray *LCUScanModules(NSURL *folder){
    NSMutableArray *list=[NSMutableArray new];
    NSArray *names=[NSFileManager.defaultManager contentsOfDirectoryAtPath:folder.path error:NULL];
    if(!names)return nil; // An unreadable root must not replace a usable native page.
    for(NSString *name in [names sortedArrayUsingSelector:@selector(localizedStandardCompare:)]){
        NSString *base=LCUClassicName(name);
        NSURL *file=[folder URLByAppendingPathComponent:name];
        struct stat st;
        BOOL exists=lstat(file.fileSystemRepresentation,&st)==0;
        BOOL loader=[base.lowercaseString isEqual:@"tweakloader.dylib"];
        if(loader||!exists||!S_ISREG(st.st_mode)||![base.pathExtension.lowercaseString isEqual:@"dylib"]||[base hasPrefix:@"."]){
            NSString *kind=loader?@"内置加载器":(exists&&S_ISDIR(st.st_mode)?@"文件夹 · 原生管理":@"原生管理");
            [list addObject:@{@"name":name,@"kind":kind}];
            continue;
        }
        NSData *data=LCUModuleData(file);
        NSString *reason=nil;
        NSDictionary *info=LCUReadInfo(data,&reason);
        NSString *hash=LCUHash(data);
        NSDictionary *binding=LCUBinding(info,name);
        NSString *previous=info?[NSUserDefaults.standardUserDefaults stringForKey:[@"LCU.previous." stringByAppendingString:info[@"uuid"]]]:nil;
        BOOL rollback=previous.length==64&&[previous rangeOfCharacterFromSet:[[NSCharacterSet characterSetWithCharactersInString:@"0123456789abcdef"] invertedSet]].location==NSNotFound&&[NSFileManager.defaultManager fileExistsAtPath:LCUBackup(name,previous).path];
        [list addObject:@{@"problem":reason?:@"",@"name":name,@"file":file,@"uuid":info[@"uuid"]?:@"",@"hash":hash?:@"",@"binding":binding?:@{},@"previous":rollback?previous:@""}];
    }
    return list;
}

typedef void (^LCUInstallResult)(NSString *error);
typedef NS_ENUM(NSUInteger, LCUFileOperation){LCUUpgrade,LCURollback,LCUResign};
static void LCUInstallModule(NSDictionary *module,NSDictionary *binding,NSData *bytes,NSString *digest,LCUFileOperation operation,LCUInstallResult result){
    NSFileManager *fm=NSFileManager.defaultManager;
    NSURL *target=module[@"file"];
    NSString *name=module[@"name"];
    NSData *old=LCUModuleData(target);
    if(![LCUHash(old) isEqual:module[@"hash"]]||![target isEqual:[LCUModuleFolder() URLByAppendingPathComponent:name]]){
        result(@"原模块已变化，请刷新后再试。");return;
    }
    if(![LCUHash(bytes) isEqual:digest]){result(@"文件大小或 SHA-256 校验失败。");return;}
    NSDictionary *candidate=LCUInspect(bytes);
    if(!candidate){result(@"需要适用于本机系统的 arm64 iOS 动态库。");return;}
    if(operation==LCUUpgrade&&[candidate[@"uuid"] isEqual:module[@"uuid"]]){result(@"该文件与当前模块的构建标识相同。");return;}
    Class<LCUModuleSigner> signer=(id)NSClassFromString(@"LCUtils");
    SEL selector=LCUSigningSelector(signer);
    if(!selector){
        result(@"当前 LiveContainer 没有可用的模块签名接口。");return;
    }
    NSURL *stage=[LCUModuleStore() URLByAppendingPathComponent:[NSUUID.UUID.UUIDString stringByAppendingString:@".dylib"]];
    NSError *err=nil;
    if(![fm createDirectoryAtURL:LCUModuleStore() withIntermediateDirectories:YES attributes:nil error:&err]||
       ![bytes writeToURL:stage options:NSDataWritingWithoutOverwriting error:&err]){
        result(err.localizedDescription?:@"无法保存更新文件。");return;
    }
    LCUInstallResult finish=^(NSString *error){
        [fm removeItemAtURL:stage error:NULL];
        result(error);
    };
    void (^completion)(BOOL,NSError *)=^(BOOL ok,NSError *error){
        if(!ok||error){finish(error.localizedDescription?:@"签名失败，请检查 LiveContainer 证书。");return;}
        NSData *signedFile=LCUModuleData(stage);
        NSDictionary *checked=LCUInspect(signedFile);
        if(![checked[@"signed"] boolValue]||![checked[@"uuid"] isEqual:candidate[@"uuid"]]){
            finish(@"签名后模块检查失败。");return;
        }
        NSString *newHash=LCUHash(signedFile);
        if(operation!=LCUResign){
            NSURL *backup=LCUBackup(name,module[@"hash"]);
            NSError *failure=nil;
            if(![fm createDirectoryAtURL:backup.URLByDeletingLastPathComponent withIntermediateDirectories:YES attributes:nil error:&failure]||
               (![fm fileExistsAtPath:backup.path]&&![old writeToURL:backup options:NSDataWritingWithoutOverwriting error:&failure])||
               ![LCUHash(LCUModuleData(backup)) isEqual:module[@"hash"]]){
                finish(failure.localizedDescription?:@"旧版备份校验失败。");return;
            }
        }
        if(![LCUHash(LCUModuleData(target)) isEqual:module[@"hash"]]||
           ![LCUHash(LCUModuleData(stage)) isEqual:newHash]){
            finish(@"签名期间文件已变化，操作已停止。");return;
        }
        if(rename(stage.fileSystemRepresentation,target.fileSystemRepresentation)!=0){
            finish(@"无法完成原子替换，已保留旧版。");return;
        }
        if(operation==LCUResign){result(nil);return;}
        NSUserDefaults *defaults=NSUserDefaults.standardUserDefaults;
        if(binding.count)[defaults setObject:binding forKey:LCUBindingKey(checked[@"uuid"])];
        [defaults setObject:module[@"hash"] forKey:[@"LCU.previous." stringByAppendingString:checked[@"uuid"]]];
        result(nil);
    };
    if(selector==@selector(signFilesWithURLs:completionHandler:))
        [signer signFilesWithURLs:@[stage] completionHandler:completion];
    else
        [signer signFilesWithZSignWithURLs:@[stage] completionHandler:completion];
}
