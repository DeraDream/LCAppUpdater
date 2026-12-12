#import <objc/runtime.h>
#import <UIKit/UIKit.h>
#import <JavaScriptCore/JavaScriptCore.h>
#import "core.h"
#import "Badges.h"
#import "UpdatesUI.h"

@protocol LCGroupPath
+ (NSURL *)appGroupPath;
@end

static NSDictionary *scan(NSMutableDictionary *keys) {
    NSFileManager *fm=NSFileManager.defaultManager;
    NSURL *doc=[fm URLsForDirectory:NSDocumentDirectory inDomains:NSUserDomainMask].lastObject;
    Class<LCGroupPath> c=(id)NSClassFromString(@"LCSharedUtils");
    NSURL *group=[(id)c respondsToSelector:@selector(appGroupPath)]?[c appGroupPath]:nil;
    if (!group) group=[fm containerURLForSecurityApplicationGroupIdentifier:@"group.com.SideStore.SideStore"];
    NSMutableArray *roots=[NSMutableArray arrayWithObject:doc];
    if(group)[roots addObject:[group URLByAppendingPathComponent:@"LiveContainer"]];
    NSMutableDictionary *d=[NSMutableDictionary dictionary];
    for(NSURL *root in roots){
        NSURL *dir=[root URLByAppendingPathComponent:@"Applications"];
        for(NSURL *u in [fm contentsOfDirectoryAtURL:dir includingPropertiesForKeys:nil options:0 error:NULL]){
            if(![u.pathExtension isEqual:@"app"])continue;
            NSDictionary *i=[NSDictionary dictionaryWithContentsOfURL:[u URLByAppendingPathComponent:@"Info.plist"]];
            NSDictionary *m=[NSDictionary dictionaryWithContentsOfURL:[u URLByAppendingPathComponent:@"LCAppInfo.plist"]];
            NSString *key=m[@"LCOrignalBundleIdentifier"]?:i[@"LCOrignalBundleIdentifier"]?:i[@"LCBundleIdentifier"]?:i[@"CFBundleIdentifier"];
            if(![key isKindOfClass:NSString.class]||!key.length)continue;
            key=[key stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet].lowercaseString;
            NSString *identity=[NSString stringWithFormat:@"%@:%@:%@",[root isEqual:doc]?@"local":@"shared",i[@"CFBundleIdentifier"]?:@"",u.lastPathComponent];
            keys[identity]=key;
            NSString *v=i[@"CFBundleShortVersionString"];
            if(d[key]||[m[@"isHidden"] boolValue]||[i[@"isHidden"] boolValue]||[i[@"isLocked"] boolValue]||[m[@"isLocked"] boolValue]||![v isKindOfClass:NSString.class]||!v.length)d[key]=@NO;
            else d[key]=[v stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet];
        }
    }
    return d;
}

static UITabBar *findBar(UIView *v){
    if(v.hidden||v.alpha<0.01)return nil;
    if([v isKindOfClass:UITabBar.class])return (id)v;
    for(UIView *child in v.subviews){
        UITabBar *b=findBar(child);
        if(b)return b;
    }
    return nil;
}

#import "SourcesUI.h"
@protocol LCUGridRemoval
-(NSDictionary *)allEntriesByKey;
-(void)confirmUninstallEntry:(id)entry;
@end

@interface LCUController : NSObject
@end
@implementation LCUController {
    JSContext *js;
    LCURowHost *rowHost;
    LCUSourceGrid *sourceGrid;
    NSDictionary *library,*waitingItem;
    NSString *waitingIdentity;
    BOOL nativeSources;
    NSTimeInterval waitUntil;
    NSDictionary *local,*gridKeys;
    NSSet *badgeIDs,*badgeKeys;
    NSMutableArray *badges;
    NSArray *rows,*pending,*sources;
    NSMutableArray *queue;
    NSDictionary *running;
    NSTimeInterval nextFetch,nextScan,deadline;
    BOOL busy,scanning,wasSource;
    __weak UIWindow *window;
}
-(instancetype)init {
    if((self=[super init])){
        js=[JSContext new];
        [js evaluateScript:[NSString stringWithUTF8String:(const char *)core_js]];
        badges=[NSMutableArray new];
        rowHost=[LCURowHost new];
        rowHost.row=[[LCUUpdateRow alloc] initWithFrame:CGRectZero];
        [rowHost.row addTarget:self action:@selector(menu) forControlEvents:UIControlEventTouchUpInside];
        [NSTimer scheduledTimerWithTimeInterval:0.6 target:self selector:@selector(tick:) userInfo:nil repeats:YES];
    }
    return self;
}
-(void)rebuild {
    pending=[[js[@"updates"] callWithArguments:@[rows?:@[],local?:@{},sources?:@[]]] toArray];
    NSDictionary *index=[[js[@"badgeIndex"] callWithArguments:@[pending?:@[],gridKeys?:@{}]] toDictionary];
    badgeIDs=[NSSet setWithArray:index[@"ids"]?:@[]];
    badgeKeys=[NSSet setWithArray:index[@"keys"]?:@[]];
    [self refreshGrid];
}
-(void)refreshGrid {
    if(!sourceGrid||!sources)return;
    NSMutableArray *groups=[NSMutableArray new];
    for(NSString *url in sources){
        NSDictionary *group=library[url];
        NSMutableDictionary *copy=group.mutableCopy?:[@{@"source":url,@"name":[NSURL URLWithString:url].host?:@"未知源",@"error":busy?@"载入中…":@"载入失败 · 重试"} mutableCopy];
        copy[@"items"]=[[js[@"sourceItems"] callWithArguments:@[group[@"items"]?:@[],local?:NSNull.null]] toArray]?:@[];
        [groups addObject:copy];
    }
    [sourceGrid displayGroups:groups busy:busy];
}
-(void)fetch:(NSArray *)urls only:(NSString *)single {
    if(busy)return;
    busy=YES;
    sources=urls.copy;
    NSMutableDictionary *result=single?library.mutableCopy:[NSMutableDictionary new];
    if(!result)result=[NSMutableDictionary new];
    if(single)[result removeObjectForKey:single];
    [self refreshGrid];
    dispatch_group_t g=dispatch_group_create();
    for(NSString *s in urls){
        if(single&&![s isEqual:single])continue;
        NSURL *u=LCUSecureURL(s,nil);
        if(!u){
            result[s]=@{@"source":s,@"name":[NSURL URLWithString:s].host?:@"未知源",@"error":@"请使用 HTTPS"};
            continue;
        }
        dispatch_group_enter(g);
        NSURLRequest *req=[NSURLRequest requestWithURL:u cachePolicy:NSURLRequestReloadIgnoringLocalCacheData timeoutInterval:25];
        [[NSURLSession.sharedSession dataTaskWithRequest:req completionHandler:^(NSData *data,NSURLResponse *response,NSError *err){
            id json=(!err&&data.length&&data.length<16000000&&[response.URL.scheme isEqual:@"https"]&&[(NSHTTPURLResponse *)response statusCode]==200)?[NSJSONSerialization JSONObjectWithData:data options:0 error:NULL]:nil;
            dispatch_async(dispatch_get_main_queue(),^{
                if([json isKindOfClass:NSDictionary.class]&&[json[@"apps"] isKindOfClass:NSArray.class]){
                    NSMutableArray *items=[NSMutableArray new];
                    for(NSDictionary *item in [[self->js[@"catalog"] callWithArguments:@[json[@"apps"]]] toArray]){
                        NSMutableDictionary *r=item.mutableCopy;
                        r[@"url"]=LCUSecureURL(item[@"url"],response.URL).absoluteString?:@"";
                        r[@"icon"]=LCUSecureURL(item[@"icon"],response.URL).absoluteString?:@"";
                        r[@"source"]=s;
                        [items addObject:r];
                    }
                    NSString *name=[json[@"name"] isKindOfClass:NSString.class]?json[@"name"]:nil;
                    NSString *icon=LCUSecureURL(json[@"iconURL"],response.URL).absoluteString;
                    result[s]=@{@"name":name.length?name:u.host,@"source":s,@"icon":icon?:items.firstObject[@"icon"]?:@"",@"items":items};
                }
                dispatch_group_leave(g);
            });
        }] resume];
    }
    dispatch_group_notify(g,dispatch_get_main_queue(),^{
        self->library=result;
        NSMutableArray *flat=[NSMutableArray new];
        for(NSString *s in urls)for(NSDictionary *row in result[s][@"items"]){
            if(![row[@"url"] length])continue;
            [flat addObject:@{@"id":row[@"id"],@"version":row[@"version"],@"source":s,@"url":row[@"url"],@"name":row[@"name"]}];
        }
        self->rows=flat;
        self->busy=NO;
        [self rebuild];
    });
}
-(void)alert:(NSString *)message {
    UIAlertController *a=[UIAlertController alertControllerWithTitle:@"LCAppUpdater" message:message preferredStyle:UIAlertControllerStyleAlert];
    [a addAction:[UIAlertAction actionWithTitle:@"好" style:UIAlertActionStyleDefault handler:nil]];
    [window.rootViewController presentViewController:a animated:YES completion:nil];
}
-(void)menu {
    if(!running&&queue.count){queue=nil; [self alert:@"已取消等待中的更新。"];return;}
    if(running){[queue removeAllObjects]; [self alert:@"已取消后续队列。当前安装请在 LiveContainer 中处理。"];return;}
    NSArray *snapshot=pending;
    if(!snapshot.count||window.rootViewController.presentedViewController)return;
    void (^choose)(NSArray *)=^(NSArray *items){
        if(self->running||self->queue.count)return;
        self->queue=items.mutableCopy;
        self->nextScan=0;
    };
    if(snapshot.count==1){
        NSDictionary *item=snapshot.firstObject;
        NSString *message=[NSString stringWithFormat:@"%@ → %@\n%@\n替换时请选择原应用，重要数据请先备份。",local[item[@"id"]],item[@"version"],[NSURL URLWithString:item[@"url"]].host];
        UIAlertController *alert=[UIAlertController alertControllerWithTitle:[@"更新 " stringByAppendingString:item[@"name"]] message:message preferredStyle:UIAlertControllerStyleAlert];
        [alert addAction:[UIAlertAction actionWithTitle:@"立即更新" style:UIAlertActionStyleDefault handler:^(UIAlertAction *action){choose(snapshot);}]];
        [alert addAction:[UIAlertAction actionWithTitle:@"取消" style:UIAlertActionStyleCancel handler:nil]];
        [window.rootViewController presentViewController:alert animated:YES completion:nil];
        return;
    }
    LCUUpdatesSheet *sheet=[[LCUUpdatesSheet alloc] initWithStyle:UITableViewStyleInsetGrouped];
    sheet.items=snapshot;
    sheet.installed=local;
    sheet.choose=choose;
    UINavigationController *nav=[[UINavigationController alloc] initWithRootViewController:sheet];
    nav.modalPresentationStyle=UIModalPresentationPageSheet;
    nav.sheetPresentationController.detents=@[[UISheetPresentationControllerDetent mediumDetent],[UISheetPresentationControllerDetent largeDetent]];
    nav.sheetPresentationController.prefersGrabberVisible=YES;
    [window.rootViewController presentViewController:nav animated:YES completion:nil];
}
-(void)advance:(NSTimeInterval)now {
    NSString *step=[[js[@"queueStep"] callWithArguments:@[running?:NSNull.null,queue.firstObject?:NSNull.null,local?:@{},pending?:@[],sources?:@[],@(now>=deadline),@(scanning),@(busy)]] toString];
    if([step isEqual:@"complete"]){running=nil;nextScan=0;return;}
    if([step isEqual:@"timeout"]||[step isEqual:@"stale"]){
        running=nil;queue=nil;
        [self alert:[step isEqual:@"timeout"]?@"未检测到目标版本，队列已停止。请检查原生安装结果。":@"应用或源信息已变化，队列已停止。请重新选择更新。"];
        return;
    }
    if(![step isEqual:@"start"])return;
    NSDictionary *r=queue.firstObject;
    [queue removeObjectAtIndex:0];
    running=r;
    deadline=now+600;
    [NSNotificationCenter.defaultCenter postNotificationName:@"InstallAppNotification" object:@{@"url":[NSURL URLWithString:r[@"url"]]}];
}
-(void)performSourceItem:(NSDictionary *)item {
    if(running||queue.count||busy||waitingItem){
        [self alert:@"当前任务尚未结束，请稍后再试。"];return;
    }
    UITabBar *bar=findBar(window);
    if(bar.items.count<4||bar.selectedItem!=bar.items.firstObject)return;
    UITabBarController *tabs=nil;
    for(UIResponder *p=bar.nextResponder;p;p=p.nextResponder)
        if([p isKindOfClass:UITabBarController.class]){tabs=(id)p;break;}
    waitingIdentity=[gridKeys allKeysForObject:item[@"id"]].firstObject;
    waitingItem=item;
    nextScan=0;
    waitUntil=NSProcessInfo.processInfo.systemUptime+20;
    if(tabs.viewControllers.count>=4&&tabs.tabBar==bar){
        tabs.selectedIndex=1;
        [sourceGrid removeFromSuperview];
    }else{
        [self alert:@"请在 20 秒内切换到 App 页继续。"];
    }
}
-(void)continueSourceItem:(NSTimeInterval)now {
    if(!waitingItem)return;
    if(now>waitUntil){waitingItem=nil;[self alert:@"操作已超时，请重新选择应用。"];return;}
    if(busy||scanning||nextScan==0)return;
    NSDictionary *item=waitingItem;
    waitingItem=nil;
    NSArray *items=library[item[@"source"]][@"items"];
    NSArray *identities=[gridKeys allKeysForObject:item[@"id"]];
    BOOL identityOK=[item[@"action"] isEqual:@"install"]?identities.count==0:(identities.count==1&&[waitingIdentity isEqual:identities.firstObject]);
    if(!identityOK||running||queue.count||![sources containsObject:item[@"source"]]||
       ![[js[@"sourceCheck"] callWithArguments:@[item,items?:@[],local?:@{}]] toBool]){
        [self alert:@"应用状态或来源已变化，请重新选择。"];return;
    }
    if([item[@"action"] isEqual:@"remove"]){
        NSString *key=identities.firstObject;
        if([key hasPrefix:@"shared:"]){[self alert:@"共享应用请先在 App 页解除共享后再卸载。"];return;}
        id<LCUGridRemoval> grid=installRowLayout()?(id)visibleGrid(window):nil;
        if(key&&[(id)grid respondsToSelector:@selector(allEntriesByKey)]&&[(id)grid respondsToSelector:@selector(confirmUninstallEntry:)]){
            id entry=grid.allEntriesByKey[key];
            if(entry&&[entry isKindOfClass:NSClassFromString(@"LGEntry")]){
                [grid confirmUninstallEntry:entry];
                nextScan=0;
                return;
            }
        }
        [self alert:[NSString stringWithFormat:@"请在 App 页长按「%@」并选择卸载，再按提示决定是否保留数据。",item[@"name"]]];
        return;
    }
    NSURL *url=LCUSecureURL(item[@"url"],nil);
    if(!url)return;
    running=item;
    deadline=now+600;
    [NSNotificationCenter.defaultCenter postNotificationName:@"InstallAppNotification" object:@{@"url":url}];
}
-(void)showSources:(UITabBar *)bar {
    if(nativeSources)return;
    if(!sourceGrid){
        sourceGrid=[[LCUSourceGrid alloc] initWithFrame:CGRectZero];
        __weak typeof(self) weakSelf=self;
        sourceGrid.refresh=^(NSString *url){
            typeof(self) owner=weakSelf;
            if(!owner||owner->busy)return;
            NSArray *saved=[NSUserDefaults.standardUserDefaults stringArrayForKey:@"LCAltStoreSourceURLs"]?:@[];
            [owner fetch:saved only:[saved isEqual:owner->sources]?url:nil];
        };
        sourceGrid.manage=^(NSString *name){
            typeof(self) owner=weakSelf;
            if(!owner)return;
            owner->nativeSources=YES;
            [owner->sourceGrid removeFromSuperview];
            [owner alert:name?[NSString stringWithFormat:@"在原生源页面找到「%@」，点击右侧 … 管理或删除。切换到 App 再返回即可恢复网格。",name]:@"请点击原生页面右上角 ＋ 添加源。切换到 App 再返回即可恢复网格。"];
        };
        sourceGrid.performItem=^(NSDictionary *item){[weakSelf performSourceItem:item];};
        [self refreshGrid];
    }
    UIViewController *host=window.rootViewController;
    sourceGrid.host=host;
    CGRect tab=[bar convertRect:bar.bounds toView:host.view];
    CGFloat bottom=CGRectGetMinY(tab);
    if(bottom<150||bottom>host.view.bounds.size.height)bottom=host.view.bounds.size.height-host.view.safeAreaInsets.bottom-64;
    sourceGrid.frame=CGRectMake(0,0,host.view.bounds.size.width,bottom);
    if(sourceGrid.superview!=host.view)[host.view addSubview:sourceGrid];
}
// Scope the menu action to the synchronous presentation of the pressed grid cell.
-(void)installGridMenu {
    static BOOL installed;
    if(installed)return;
    Class grid=NSClassFromString(@"LGGridController");
    if(!grid)return;
    SEL show=NSSelectorFromString(@"showActionsForEntry:cell:");
    SEL present=NSSelectorFromString(@"presentAlert:retries:");
    Method a=class_getInstanceMethod(grid,show), b=class_getInstanceMethod(grid,present);
    if(!a||!b||method_getNumberOfArguments(a)!=4||method_getNumberOfArguments(b)!=4)return;
    char type[32];
    method_getArgumentType(b,3,type,sizeof(type));
    if(strcmp(type,@encode(NSInteger)))return;
    method_getArgumentType(a,3,type,sizeof(type));
    if(type[0]!='@')return;
    installed=YES;
    void (*oldShow)(id,SEL,id,id)=(void (*)(id,SEL,id,id))method_getImplementation(a);
    void (*oldPresent)(id,SEL,UIAlertController *,NSInteger)=(void (*)(id,SEL,UIAlertController *,NSInteger))method_getImplementation(b);
    static char context;
    IMP showHook=imp_implementationWithBlock(^(id owner,id entry,id cell){
        NSString *key=[cell respondsToSelector:@selector(representedEntryKey)]?[(id<LCUGridItem>)cell representedEntryKey]:nil;
        objc_setAssociatedObject(owner,&context,key,OBJC_ASSOCIATION_COPY_NONATOMIC);
        @try { oldShow(owner,show,entry,cell); }
        @finally { objc_setAssociatedObject(owner,&context,nil,OBJC_ASSOCIATION_ASSIGN); }
    });
    IMP presentHook=imp_implementationWithBlock(^(id owner,UIAlertController *sheet,NSInteger retries){
        NSString *key=objc_getAssociatedObject(owner,&context);
        if(key.length && sheet.preferredStyle==UIAlertControllerStyleActionSheet && !self->running && !self->queue.count){
            JSValue *match=[self->js[@"menuUpdate"] callWithArguments:@[self->pending?:@[],self->gridKeys?:@{},key]];
            NSDictionary *row=match.isObject?[match toDictionary]:nil;
            if(row){
                NSString *title=[NSString stringWithFormat:@"更新到 %@ · %@",row[@"version"],[NSURL URLWithString:row[@"url"]].host];
                [sheet addAction:[UIAlertAction actionWithTitle:title style:UIAlertActionStyleDefault handler:^(UIAlertAction *action){
                    if(self->running||self->queue.count)return;
                    if(![self->pending containsObject:row]||![self->gridKeys[key] isEqual:row[@"id"]])return;
                    self->queue=[NSMutableArray arrayWithObject:row];
                    self->nextScan=0;
                }]];
            }
        }
        oldPresent(owner,present,sheet,retries);
    });
    class_replaceMethod(grid,present,presentHook,method_getTypeEncoding(b));
    class_replaceMethod(grid,show,showHook,method_getTypeEncoding(a));
}
-(void)tick:(NSTimer *)timer {
    [self installGridMenu];
    for(UIView *badge in badges)[badge removeFromSuperview];
    [badges removeAllObjects];
    UIApplication *app=UIApplication.sharedApplication;
    if(app.applicationState!=UIApplicationStateActive)return;
    window=nil;
    for(UIScene *scene in app.connectedScenes)
        if(scene.activationState==UISceneActivationStateForegroundActive&&[scene isKindOfClass:UIWindowScene.class])
            for(UIWindow *w in ((UIWindowScene *)scene).windows)if(w.isKeyWindow)window=w;
    if(!window||window.rootViewController.presentedViewController)return;
    UITabBar *bar=findBar(window);
    if(bar.items.count<4){[sourceGrid removeFromSuperview];return;}
    BOOL source=bar.selectedItem==bar.items.firstObject;
    BOOL apps=bar.selectedItem==bar.items[1];
    if(!source){[sourceGrid removeFromSuperview];nativeSources=NO;}
    if(!apps)[rowHost sync:window label:@""];
    if(!source&&!apps){waitingItem=nil;return;}
    NSTimeInterval now=NSProcessInfo.processInfo.systemUptime;
    NSArray *urls=[NSUserDefaults.standardUserDefaults stringArrayForKey:@"LCAltStoreSourceURLs"]?:@[];
    if(!busy&&(now>=nextFetch||![urls isEqual:sources]||(wasSource&&apps&&!waitingItem&&nextFetch-now<285))){
        nextFetch=now+300;
        [self fetch:urls only:nil];
    }
    wasSource=source;
    if(!scanning&&now>=nextScan){
        scanning=YES;
        nextScan=now+(running?2:5);
        dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY,0),^{
            NSMutableDictionary *keys=[NSMutableDictionary new];
            NSDictionary *d=scan(keys);
            dispatch_async(dispatch_get_main_queue(),^{
                BOOL changed=![self->local isEqual:d]||![self->gridKeys isEqual:keys];
                self->local=d;
                self->gridKeys=keys;
                self->scanning=NO;
                if(changed)[self rebuild];
            });
        });
    }
    if(source){
        if(waitingItem&&now>waitUntil){waitingItem=nil;[self alert:@"操作已超时，请重新选择。"];}
        [self showSources:bar];
        return;
    }
    if(waitingItem){[self continueSourceItem:now];return;}
    [self advance:now];
    if(badgeIDs.count)markApps(window,badgeIDs,badgeKeys,badges);
    NSString *label=[[js[@"rowTitle"] callWithArguments:@[pending?:@[],running?:NSNull.null,@(queue.count)]] toString];
    [rowHost sync:window label:label];
}
@end

__attribute__((constructor)) static void startUpdater(void){
    dispatch_async(dispatch_get_main_queue(),^{
        static LCUController *controller;
        if(!controller&&NSClassFromString(@"LCAppInfo")&&NSClassFromString(@"LCSharedUtils"))controller=[LCUController new];
    });
}
