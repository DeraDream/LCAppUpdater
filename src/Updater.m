#import <objc/runtime.h>
#import <UIKit/UIKit.h>
#import <JavaScriptCore/JavaScriptCore.h>
#import "core.h"
#import "Badges.h"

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
            key=key.lowercaseString;
            NSString *identity=[NSString stringWithFormat:@"%@:%@:%@",[root isEqual:doc]?@"local":@"shared",i[@"CFBundleIdentifier"]?:@"",u.lastPathComponent];
            keys[identity]=key;
            NSString *v=i[@"CFBundleShortVersionString"];
            if(d[key]||[m[@"isHidden"] boolValue]||[i[@"isHidden"] boolValue]||[i[@"isLocked"] boolValue]||[m[@"isLocked"] boolValue]||![v isKindOfClass:NSString.class])d[key]=@NO;
            else d[key]=v;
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

@interface LCUButton : UIButton
@property(copy) NSString *key;
@property(strong) NSObject *original;
@property(strong) NSObject *metadata;
@property(copy) NSString *expected;
@end
@implementation LCUButton
@end

@interface LCUController : NSObject
@end
@implementation LCUController {
    JSContext *js;
    UIButton *banner;
    NSMutableArray<LCUButton *> *covers;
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
        covers=[NSMutableArray new];
        badges=[NSMutableArray new];
        banner=[UIButton buttonWithType:UIButtonTypeSystem];
        UIButtonConfiguration *style=[UIButtonConfiguration plainButtonConfiguration];
        style.baseForegroundColor=UIColor.labelColor;
        style.imagePadding=5;
        style.contentInsets=NSDirectionalEdgeInsetsMake(0,0,0,0);
        style.cornerStyle=UIButtonConfigurationCornerStyleCapsule;
        UIBackgroundConfiguration *glass=[UIBackgroundConfiguration clearConfiguration];
        glass.visualEffect=[UIBlurEffect effectWithStyle:UIBlurEffectStyleSystemMaterial];
        glass.strokeWidth=0.5;
        glass.strokeColor=[UIColor.labelColor colorWithAlphaComponent:0.12];
        glass.backgroundInsets=NSDirectionalEdgeInsetsMake(6,0,6,0);
        style.background=glass;
        banner.configuration=style;
        [banner addTarget:self action:@selector(menu) forControlEvents:UIControlEventTouchUpInside];
        [NSTimer scheduledTimerWithTimeInterval:0.6 target:self selector:@selector(tick:) userInfo:nil repeats:YES];
    }
    return self;
}
-(void)rebuild {
    pending=[[js[@"updates"] callWithArguments:@[rows?:@[],local?:@{},sources?:@[]]] toArray];
    NSDictionary *index=[[js[@"badgeIndex"] callWithArguments:@[pending?:@[],gridKeys?:@{}]] toDictionary];
    badgeIDs=[NSSet setWithArray:index[@"ids"]?:@[]];
    badgeKeys=[NSSet setWithArray:index[@"keys"]?:@[]];
}
-(void)fetch:(NSArray *)urls {
    busy=YES;
    sources=urls.copy;
    NSMutableArray *result=[NSMutableArray new];
    dispatch_group_t g=dispatch_group_create();
    for(id s in urls){
        if(![s isKindOfClass:NSString.class])continue;
        NSURL *u=[NSURL URLWithString:s];
        if(![u.scheme.lowercaseString isEqual:@"https"]||!u.host.length)continue;
        dispatch_group_enter(g);
        NSURLRequest *req=[NSURLRequest requestWithURL:u cachePolicy:NSURLRequestReloadIgnoringLocalCacheData timeoutInterval:25];
        [[NSURLSession.sharedSession dataTaskWithRequest:req completionHandler:^(NSData *data,NSURLResponse *response,NSError *err){
            id json=(!err&&data.length&&data.length<16000000&&[response.URL.scheme isEqual:@"https"]&&[(NSHTTPURLResponse *)response statusCode]==200)?[NSJSONSerialization JSONObjectWithData:data options:0 error:NULL]:nil;
            dispatch_async(dispatch_get_main_queue(),^{
                if([json isKindOfClass:NSDictionary.class]&&[json[@"apps"] isKindOfClass:NSArray.class]){
                    for(NSDictionary *item in [[self->js[@"catalog"] callWithArguments:@[json[@"apps"]]] toArray]){
                        NSURL *link=[NSURL URLWithString:item[@"url"] relativeToURL:response.URL].absoluteURL;
                        if(![link.scheme.lowercaseString isEqual:@"https"]||!link.host.length)continue;
                        NSMutableDictionary *r=item.mutableCopy;
                        r[@"url"]=link.absoluteString;
                        r[@"source"]=s;
                        [result addObject:r];
                    }
                }
                dispatch_group_leave(g);
            });
        }] resume];
    }
    dispatch_group_notify(g,dispatch_get_main_queue(),^{
        self->rows=result;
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
    UIAlertController *a=[UIAlertController alertControllerWithTitle:@"可用更新" message:@"请核对下载域名。替换时选择原应用，重要数据请先备份。" preferredStyle:UIAlertControllerStyleAlert];
    NSArray *snapshot=pending;
    NSMutableArray *choices=[NSMutableArray new];
    for(NSDictionary *r in snapshot)[choices addObject:@[r]];
    if(snapshot.count>1)[choices addObject:snapshot];
    for(NSArray *list in choices){
        NSDictionary *r=list[0];
        NSString *title=list.count>1?@"全部更新":[NSString stringWithFormat:@"%@ %@ → %@ (%@)",r[@"name"],local[r[@"id"]],r[@"version"],[NSURL URLWithString:r[@"url"]].host];
        [a addAction:[UIAlertAction actionWithTitle:title style:UIAlertActionStyleDefault handler:^(UIAlertAction *action){
            self->queue=list.mutableCopy;
            self->nextScan=0;
        }]];
    }
    [a addAction:[UIAlertAction actionWithTitle:@"重新检查" style:UIAlertActionStyleDefault handler:^(UIAlertAction *action){self->nextFetch=0;}]];
    [a addAction:[UIAlertAction actionWithTitle:@"取消" style:UIAlertActionStyleCancel handler:nil]];
    [window.rootViewController presentViewController:a animated:YES completion:nil];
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
// Only use visible, paired metadata and Install elements. Never infer identity from an app name.
-(void)collect:(NSObject *)obj into:(NSMutableArray *)out seen:(NSHashTable *)seen depth:(int)depth {
    if(!obj||depth>45||seen.count>=1500||[seen containsObject:obj]||[obj isKindOfClass:LCUButton.class])return;
    [seen addObject:obj];
    if([obj isKindOfClass:UIView.class]){
        UIView *v=(id)obj;
        if(v.hidden||v.alpha<0.01)return;
        for(UIView *child in v.subviews)[self collect:child into:out seen:seen depth:depth+1];
    }
    if(obj.isAccessibilityElement&&obj.accessibilityLabel.length)[out addObject:obj];
    NSArray *children=obj.accessibilityElements;
    if(children.count){
        for(id child in children)[self collect:child into:out seen:seen depth:depth+1];
    }else if([NSStringFromClass(obj.class) containsString:@"Hosting"]){
        NSInteger n=[obj accessibilityElementCount];
        if(n>0&&n<500)for(NSInteger i=0;i<n;i++)[self collect:[obj accessibilityElementAtIndex:i] into:out seen:seen depth:depth+1];
    }
}
-(void)decorate {
    NSMutableArray *elements=[NSMutableArray new];
    [self collect:window into:elements seen:[NSHashTable hashTableWithOptions:NSPointerFunctionsObjectPointerPersonality] depth:0];
    for(NSObject *meta in elements){
        NSArray *parts=[meta.accessibilityLabel componentsSeparatedByString:@" • "];
        if(parts.count!=2)continue;
        NSString *key=[parts.lastObject lowercaseString];
        NSString *v=local[key];
        if(![v isKindOfClass:NSString.class])continue;
        NSString *remote=[parts.firstObject componentsSeparatedByString:@" "].firstObject;
        NSString *state=[[js[@"sourceState"] callWithArguments:@[remote,v]] toString];
        CGRect m=[window convertRect:meta.accessibilityFrame fromCoordinateSpace:window.screen.coordinateSpace];
        for(NSObject *button in elements){
            if(![@[@"安装",@"安裝",@"Install"] containsObject:button.accessibilityLabel])continue;
            CGRect f=[window convertRect:button.accessibilityFrame fromCoordinateSpace:window.screen.coordinateSpace];
            if(f.size.width<32||f.size.width>130||f.size.height<20||f.size.height>80||fabs(CGRectGetMidY(f)-CGRectGetMidY(m))>22||CGRectGetMidX(f)<CGRectGetMidX(m)||!CGRectContainsRect(window.safeAreaLayoutGuide.layoutFrame,f))continue;
            LCUButton *b=[[LCUButton alloc] initWithFrame:CGRectZero];
            b.key=key;
            b.original=button; b.metadata=meta; b.expected=meta.accessibilityLabel;
            b.frame=f;
            b.layer.cornerRadius=MIN(16,f.size.height/2);
            b.titleLabel.font=[UIFont boldSystemFontOfSize:13];
            BOOL newer=[state isEqual:@"update"];
            BOOL same=[state isEqual:@"same"];
            b.backgroundColor=newer?UIColor.systemBlueColor:(same?UIColor.systemRedColor:UIColor.systemGreenColor);
            [b setTitle:newer?@"更新":(same?@"卸载…":@"已安装") forState:UIControlStateNormal];
            [b addTarget:self action:@selector(sourceTap:) forControlEvents:UIControlEventTouchUpInside];
            [covers addObject:b];
            [window addSubview:b];
            break;
        }
    }
}
-(void)sourceTap:(LCUButton *)b {
    if(![b.metadata.accessibilityLabel isEqual:b.expected]||!CGRectEqualToRect(b.frame,[window convertRect:b.original.accessibilityFrame fromCoordinateSpace:window.screen.coordinateSpace]))return;
    if([b.currentTitle isEqual:@"更新"]){
        if(running||queue.count){[self alert:@"请先处理 App 页的更新队列。"];return;}
        if([b.original accessibilityActivate])return;
        [self alert:@"请切换到 App 页，点击蓝色更新条并核对下载域名。多源时列出最高版本。"];
    }else{
        [self alert:[NSString stringWithFormat:@"%@ 已安装（%@）。请到 App 页长按该应用，选择卸载，并按原生提示决定是否保留数据。",b.key,local[b.key]]];
    }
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
    for(UIView *v in covers)[v removeFromSuperview];
    [covers removeAllObjects];
    banner.hidden=YES;
    UIApplication *app=UIApplication.sharedApplication;
    if(app.applicationState!=UIApplicationStateActive)return;
    window=nil;
    for(UIScene *scene in app.connectedScenes)
        if(scene.activationState==UISceneActivationStateForegroundActive&&[scene isKindOfClass:UIWindowScene.class])
            for(UIWindow *w in ((UIWindowScene *)scene).windows)if(w.isKeyWindow)window=w;
    if(!window||window.rootViewController.presentedViewController)return;
    UITabBar *bar=findBar(window);
    if(bar.items.count<4)return;
    BOOL source=bar.selectedItem==bar.items.firstObject;
    BOOL apps=bar.selectedItem==bar.items[1];
    if(!source&&!apps)return;
    NSTimeInterval now=NSProcessInfo.processInfo.systemUptime;
    NSArray *urls=[NSUserDefaults.standardUserDefaults stringArrayForKey:@"LCAltStoreSourceURLs"]?:@[];
    if(!busy&&(now>=nextFetch||![urls isEqual:sources]||(wasSource&&apps&&nextFetch-now<285))){
        nextFetch=now+300;
        [self fetch:urls];
    }
    wasSource=source;
    if(!scanning&&now>=nextScan){
        scanning=YES;
        nextScan=now+(running?2:5);
        dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY,0),^{
            NSMutableDictionary *keys=[NSMutableDictionary new];
            NSDictionary *d=scan(keys);
            dispatch_async(dispatch_get_main_queue(),^{
                self->local=d;
                self->gridKeys=keys;
                self->scanning=NO;
                [self rebuild];
            });
        });
    }
    if(source){if(local.count)[self decorate];return;}
    [self advance:now];
    if(badgeIDs.count)markApps(window,badgeIDs,badgeKeys,badges);
    if(!pending.count&&!running&&!queue.count)return;
    // Keep both toolbar groups clear, including the invisible touch area.
    CGRect safe=window.safeAreaLayoutGuide.layoutFrame;
    CGFloat available=CGRectGetWidth(safe)-224;
    if(available<44)return;
    BOOL compact=available<96;
    CGFloat width=MIN(available,compact?72:108);
    NSString *count=pending.count>99?@"99+":[NSString stringWithFormat:@"%lu",(unsigned long)pending.count];
    NSString *label=running?@"安装中":queue.count?@"等待中":[count stringByAppendingString:@" 个更新"];
    NSString *text=compact?(running||queue.count?@"":count):label;
    NSString *symbol=running?@"arrow.down.circle":queue.count?@"clock":@"arrow.up.circle.fill";
    UIButtonConfiguration *style=banner.configuration;
    UIImage *glyph=[UIImage systemImageNamed:symbol withConfiguration:[UIImageSymbolConfiguration configurationWithPointSize:16 weight:UIImageSymbolWeightMedium]];
    style.image=[glyph imageWithTintColor:UIColor.systemBlueColor renderingMode:UIImageRenderingModeAlwaysOriginal];
    style.attributedTitle=[[NSAttributedString alloc] initWithString:text attributes:@{NSFontAttributeName:[UIFont systemFontOfSize:13 weight:UIFontWeightSemibold]}];
    banner.configuration=style;
    banner.accessibilityLabel=label;
    banner.accessibilityHint=running?@"停止后续更新，当前安装不受影响":queue.count?@"取消等待中的更新":@"查看可更新的应用和版本";
    banner.frame=CGRectMake(floor(CGRectGetMidX(safe)-width/2),CGRectGetMinY(safe),width,44);
    if(banner.superview!=window)[window addSubview:banner];
    banner.hidden=NO;

}
@end

__attribute__((constructor)) static void startUpdater(void){
    dispatch_async(dispatch_get_main_queue(),^{
        static LCUController *controller;
        if(NSClassFromString(@"LCAppInfo")&&NSClassFromString(@"LCSharedUtils"))controller=[LCUController new];
    });
}
