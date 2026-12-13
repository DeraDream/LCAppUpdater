#import "ModuleFiles.h"
#import "NativeMenus.h"
#import <signal.h>
#import <unistd.h>

// Match the visible native root title, not just the tab index (which also matches subfolders).
static UINavigationBar *LCUModuleRootBar(UIView *view,NSString *title){
    if(view.hidden||view.alpha<0.01)return nil;
    if([view isKindOfClass:UINavigationBar.class]){
        UINavigationBar *nav=(id)view;
        return !nav.backItem&&title.length&&[nav.topItem.title isEqual:title]?nav:nil;
    }
    for(UIView *child in view.subviews){
        UINavigationBar *found=LCUModuleRootBar(child,title);
        if(found)return found;
    }
    return nil;
}

// Only forward to a real host switch in a visible row whose full filename matches.
// Never infer identity from sort order, screen coordinates or a partial label.
static BOOL LCUHasModuleLabel(UIView *v,NSString *name){
    if([v.accessibilityLabel isEqual:name]||([v isKindOfClass:UILabel.class]&&[((UILabel *)v).text isEqual:name]))return YES;
    for(id element in v.accessibilityElements)if([element respondsToSelector:@selector(accessibilityLabel)]&&[[element accessibilityLabel] isEqual:name])return YES;
    for(UIView *sub in v.subviews)if(LCUHasModuleLabel(sub,name))return YES;
    return NO;
}
static void LCUFindModuleSwitches(UIView *v,UIView *overlay,NSString *name,NSMutableArray<UISwitch *> *matches){
    if(v==overlay||v.hidden||v.alpha<0.01)return;
    if([v isKindOfClass:UISwitch.class]){
        for(UIView *row=v.superview;row;row=row.superview){
            if([row isKindOfClass:UITableViewCell.class]||[row isKindOfClass:UICollectionViewCell.class]){
                if(LCUHasModuleLabel(row,name))[matches addObject:(UISwitch *)v];
                break;
            }
        }
        return;
    }
    for(UIView *sub in v.subviews)LCUFindModuleSwitches(sub,overlay,name,matches);
}

@interface LCUModuleManager : UITableViewController <UIGestureRecognizerDelegate>
@property(strong) JSContext *js;
@property(copy) NSArray *modules;
@property(strong) NSMutableDictionary *releases,*states,*checks;
@property(weak) UIWindow *moduleWindow;
@property(weak) UITabBar *moduleTabs;
@property(strong) UIButton *modeButton;
@property(weak) UINavigationBar *rootBar;
@property BOOL nativeMode,lockedBar,barWasEnabled,scanning;
@property(copy) NSDictionary *deferredResult;
@property struct timespec directoryStamp;
@property(strong) NSUUID *generation;
@property BOOL applying;
@property(atomic) BOOL onTweaksPage;
@property NSUInteger nativeJobs,nativeStarts,startsAtTouch,tapTicket;
@property(strong) UITapGestureRecognizer *signTap;
@property(weak) UIView *notice;
@property NSTimeInterval lastScan;
@end

@implementation LCUModuleManager
-(instancetype)initWithJS:(JSContext *)js {
    if((self=[super initWithStyle:UITableViewStyleInsetGrouped])){
        _js=js;
        [self observeHostSigning];
        _checks=[NSMutableDictionary new];
        _states=[NSMutableDictionary new];
        _releases=[NSMutableDictionary new];
    }
    return self;
}
-(void)showSigningNotice:(NSString *)text color:(UIColor *)color duration:(NSTimeInterval)duration {
    [self.notice removeFromSuperview];
    UIWindow *w=self.moduleWindow;
    if(!w)return;
    UIVisualEffectView *panel=[[UIVisualEffectView alloc] initWithEffect:[UIBlurEffect effectWithStyle:UIBlurEffectStyleSystemThickMaterial]];
    self.notice=panel;
    panel.userInteractionEnabled=NO;
    panel.clipsToBounds=YES;
    panel.layer.cornerRadius=17;
    panel.layer.cornerCurve=kCACornerCurveContinuous;
    panel.translatesAutoresizingMaskIntoConstraints=NO;
    UILabel *label=[UILabel new];
    label.text=text;
    label.textColor=color;
    label.numberOfLines=0;
    label.font=[UIFont preferredFontForTextStyle:UIFontTextStyleSubheadline];
    label.textAlignment=NSTextAlignmentCenter;
    label.translatesAutoresizingMaskIntoConstraints=NO;
    [panel.contentView addSubview:label];
    [w addSubview:panel];
    [NSLayoutConstraint activateConstraints:@[
        [panel.centerXAnchor constraintEqualToAnchor:w.safeAreaLayoutGuide.centerXAnchor],
        [panel.topAnchor constraintEqualToAnchor:w.safeAreaLayoutGuide.topAnchor constant:54],
        [panel.widthAnchor constraintLessThanOrEqualToAnchor:w.safeAreaLayoutGuide.widthAnchor constant:-32],
        [label.leadingAnchor constraintEqualToAnchor:panel.contentView.leadingAnchor constant:18],
        [label.trailingAnchor constraintEqualToAnchor:panel.contentView.trailingAnchor constant:-18],
        [label.topAnchor constraintEqualToAnchor:panel.contentView.topAnchor constant:13],
        [label.bottomAnchor constraintEqualToAnchor:panel.contentView.bottomAnchor constant:-13]
    ]];
    UIAccessibilityPostNotification(UIAccessibilityAnnouncementNotification,text);
    if(duration>0)dispatch_after(dispatch_time(DISPATCH_TIME_NOW,(int64_t)(duration*NSEC_PER_SEC)),dispatch_get_main_queue(),^{
        [UIView animateWithDuration:0.2 animations:^{panel.alpha=0;} completion:^(BOOL finished){[panel removeFromSuperview];}];
    });
}
// Observe the toolbar tap without replacing the SwiftUI button or signing twice.
-(void)trackSignButtonIn:(UIWindow *)window {
    if(self.signTap.view==window)return;
    [self.signTap.view removeGestureRecognizer:self.signTap];
    if(!window)return;
    if(!self.signTap){
        self.signTap=[[UITapGestureRecognizer alloc] initWithTarget:self action:@selector(nativeSignTapped:)];
        self.signTap.delegate=self;
        self.signTap.cancelsTouchesInView=NO;
        self.signTap.delaysTouchesEnded=NO;
    }
    [window addGestureRecognizer:self.signTap];
}
-(BOOL)gestureRecognizer:(UIGestureRecognizer *)g shouldReceiveTouch:(UITouch *)touch {
    if(g!=self.signTap||!self.onTweaksPage||self.moduleWindow.rootViewController.presentedViewController)return NO;
    NSString *localized=[NSBundle.mainBundle localizedStringForKey:@"sign" value:@"Sign" table:nil];
    BOOL sign=NO;
    for(UIView *v=touch.view;v;v=v.superview){
        if([v isKindOfClass:UINavigationBar.class]){
            if(sign)self.startsAtTouch=self.nativeStarts;
            return sign;
        }
        NSString *label=v.accessibilityLabel;
        if([label isEqual:localized]||[label isEqual:@"签名"]||[label isEqual:@"簽名"]||[label.lowercaseString isEqual:@"sign"])sign=YES;
    }
    return NO;
}
-(BOOL)gestureRecognizer:(UIGestureRecognizer *)g shouldRecognizeSimultaneouslyWithGestureRecognizer:(UIGestureRecognizer *)other {
    return g==self.signTap;
}
-(void)nativeSignTapped:(UITapGestureRecognizer *)tap {
    NSUInteger starts=self.startsAtTouch,ticket=++self.tapTicket;
    if(self.nativeStarts!=starts||self.nativeJobs)return;
    [self showSigningNotice:@"已请求宿主签名…" color:UIColor.labelColor duration:2];
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW,2*NSEC_PER_SEC),dispatch_get_main_queue(),^{
        if(self.onTweaksPage&&self.tapTicket==ticket&&self.nativeStarts==starts)
            [self showSigningNotice:@"尚未收到签名回调，请检查目录中的模块和宿主证书。" color:UIColor.labelColor duration:4];
    });
}
-(void)nativeSignResult:(NSString *)text success:(BOOL)ok {
    if(!self.onTweaksPage)return;
    UIViewController *host=self.moduleWindow.rootViewController;
    if(!host||host.presentedViewController){
        [self showSigningNotice:text color:ok?UIColor.labelColor:UIColor.systemRedColor duration:5];
        return;
    }
    [self.notice removeFromSuperview];
    [self presentSigningResultFrom:host title:ok?@"模块签名完成":@"模块签名失败" text:text];
}
-(void)presentSigningResultFrom:(UIViewController *)host title:(NSString *)title text:(NSString *)text {
    UIAlertController *alert=[UIAlertController alertControllerWithTitle:title message:text preferredStyle:UIAlertControllerStyleAlert];
    [alert addAction:[UIAlertAction actionWithTitle:@"确定" style:UIAlertActionStyleDefault handler:nil]];
    [alert addAction:[UIAlertAction actionWithTitle:@"关闭 App" style:UIAlertActionStyleDestructive handler:^(UIAlertAction *action){
        kill(getpid(),SIGKILL);
    }]];
    [host presentViewController:alert animated:YES completion:nil];
}
-(void)observeHostSigning {
    Class cls=NSClassFromString(@"LCUtils");
    SEL sel=LCUSigningSelector(cls);
    if(!sel)return;
    Method method=class_getClassMethod(cls,sel);
    if(!method||method_getNumberOfArguments(method)!=4)return;
    char type[64];
    method_getReturnType(method,type,sizeof(type));
    if(type[0]!='@')return;
    method_getArgumentType(method,2,type,sizeof(type));
    if(type[0]!='@')return;
    method_getArgumentType(method,3,type,sizeof(type));
    if(strncmp(type,"@?",2))return;
    typedef void (^Completion)(BOOL,NSError *);
    typedef NSProgress *(*Sign)(id,SEL,NSArray *,Completion);
    Sign original=(Sign)method_getImplementation(method);
    __weak typeof(self) weakSelf=self;
    IMP observer=imp_implementationWithBlock(^NSProgress *(id owner,NSArray *urls,Completion callback){
        LCUModuleManager *manager=weakSelf;
        BOOL observe=manager.onTweaksPage&&callback&&urls.count>0;
        if(observe){
            NSString *prefix=[LCUModuleFolder().URLByResolvingSymlinksInPath.standardizedURL.path stringByAppendingString:@"/"];
            for(NSURL *file in urls){
                if(![file isKindOfClass:NSURL.class]||!file.isFileURL||![file.URLByResolvingSymlinksInPath.standardizedURL.path hasPrefix:prefix]){
                    observe=NO;break;
                }
            }
        }
        // Staged single-module files live in Application Support, not Tweaks.
        if(!observe)return original(owner,sel,urls,callback);
        NSUInteger count=urls.count;
        dispatch_async(dispatch_get_main_queue(),^{
            manager.nativeStarts++;
            manager.nativeJobs++;
            [manager updateControls];
            [manager showSigningNotice:[NSString stringWithFormat:@"正在签名 %lu 个模块…",(unsigned long)count] color:UIColor.labelColor duration:0];
        });
        return original(owner,sel,urls,^(BOOL ok,NSError *error){
            callback(ok,error);
            dispatch_async(dispatch_get_main_queue(),^{
                if(manager.nativeJobs)manager.nativeJobs--;
                if(manager.nativeJobs)return;
                [manager updateControls];
                manager.lastScan=0;
                if(manager.parentViewController)[manager reloadModules];
                if(ok&&!error){
                    NSString *text=[NSString stringWithFormat:@"✓ 已签名 %lu 个模块\n请完全退出并重新打开 LiveContainer 使签名生效。",(unsigned long)count];
                    [manager nativeSignResult:text success:YES];
                }else{
                    [manager nativeSignResult:error.localizedDescription?:@"请检查宿主证书和原生错误提示。" success:NO];
                }
            });
        });
    });
    class_replaceMethod(object_getClass(cls),sel,observer,method_getTypeEncoding(method));
}
-(void)unlockBar {
    if(self.lockedBar)self.rootBar.userInteractionEnabled=self.barWasEnabled;
    self.lockedBar=NO;
}
-(void)updateControls {
    BOOL busy=self.applying||self.nativeJobs;
    self.viewIfLoaded.userInteractionEnabled=!busy;
    self.modeButton.enabled=!busy;
    if(busy&&self.rootBar&&!self.lockedBar){
        self.barWasEnabled=self.rootBar.userInteractionEnabled;
        self.rootBar.userInteractionEnabled=NO;
        self.lockedBar=YES;
    }else if(!busy)[self unlockBar];
}
-(void)detachList {
    [self.modeButton removeFromSuperview];
    [self unlockBar];
    self.rootBar=nil;
    if(!self.parentViewController)return;
    [self willMoveToParentViewController:nil];
    [self.view removeFromSuperview];
    [self removeFromParentViewController];
}
-(void)nativeManagement {
    if(self.applying||self.nativeJobs)return;
    self.nativeMode=YES;
    [self detachList];
    [self sync:self.moduleTabs];
}
-(void)toggleMode {
    if(self.applying||self.nativeJobs)return;
    if(!self.nativeMode){[self nativeManagement];return;}
    self.nativeMode=NO;
    [self sync:self.moduleTabs];
}
-(void)placeModeButtonIn:(UIView *)host bottom:(CGFloat)bottom {
    if(!self.modeButton){
        UIButtonConfiguration *style=[UIButtonConfiguration grayButtonConfiguration];
        style.cornerStyle=UIButtonConfigurationCornerStyleCapsule;
        self.modeButton=[UIButton buttonWithConfiguration:style primaryAction:nil];
        [self.modeButton addTarget:self action:@selector(toggleMode) forControlEvents:UIControlEventTouchUpInside];
    }
    UIButton *button=self.modeButton;
    if(!button.superview||button.selected!=self.nativeMode){
        button.selected=self.nativeMode;
        UIButtonConfiguration *style=button.configuration;
        style.image=[UIImage systemImageNamed:self.nativeMode?@"list.bullet":@"puzzlepiece.extension"];
        button.configuration=style;
        button.accessibilityLabel=self.nativeMode?@"原生列表，切换到增强列表":@"增强列表，切换到原生列表";
    }
    button.enabled=!self.applying&&!self.nativeJobs;
    button.frame=CGRectMake(CGRectGetMaxX(host.safeAreaLayoutGuide.layoutFrame)-56,bottom-56,44,44);
    if(button.superview!=host)[host addSubview:button];
    else if(host.subviews.lastObject!=button)[host bringSubviewToFront:button];
}
-(void)sync:(UITabBar *)bar {
    self.moduleTabs=bar;
    self.onTweaksPage=bar.window&&bar.items.count>=4&&bar.selectedItem==bar.items[2];
    self.moduleWindow=self.onTweaksPage?bar.window:nil;
    [self trackSignButtonIn:self.moduleWindow];
    if(!self.onTweaksPage){self.nativeMode=NO;self.tapTicket++;[self.notice removeFromSuperview];[self detachList];return;}
    UIViewController *host=bar.window.rootViewController;
    if(host.presentedViewController)return;
    UINavigationBar *nav=LCUModuleRootBar(host.view,bar.selectedItem.title);
    if(!nav){[self detachList];return;}
    CGRect n=[nav convertRect:nav.bounds toView:host.view],t=[bar convertRect:bar.bounds toView:host.view];
    CGFloat y=CGRectGetMaxY(n),height=CGRectGetMinY(t)-y;
    if(!CGRectIntersectsRect(n,host.view.bounds)||height<100){[self detachList];return;}
    if(self.nativeMode){[self placeModeButtonIn:host.view bottom:CGRectGetMinY(t)];return;}
    if(self.parentViewController&&self.parentViewController!=host)[self detachList];
    if(self.rootBar!=nav){[self unlockBar];self.rootBar=nav;}
    BOOL entering=self.parentViewController!=host;
    if(entering){[host addChildViewController:self];[host.view addSubview:self.view];[self didMoveToParentViewController:host];}
    self.view.frame=CGRectMake(0,y,CGRectGetWidth(host.view.bounds),height);
    [self placeModeButtonIn:host.view bottom:CGRectGetMinY(t)];
    [self updateControls];
    struct stat st;
    struct timespec stamp={0,0};
    if(!stat(LCUModuleFolder().fileSystemRepresentation,&st))stamp=st.st_mtimespec;
    BOOL changed=stamp.tv_sec!=self.directoryStamp.tv_sec||stamp.tv_nsec!=self.directoryStamp.tv_nsec;
    if(!self.applying&&!self.nativeJobs&&!self.scanning&&(entering||changed)){
        self.directoryStamp=stamp;
        [self scanChecking:!self.modules||(entering&&NSProcessInfo.processInfo.systemUptime-self.lastScan>=5*60)];
    }
    [self showDeferredResult];
}
-(void)viewDidLoad {
    [super viewDidLoad];
    self.tableView.rowHeight=UITableViewAutomaticDimension;
    self.tableView.contentInsetAdjustmentBehavior=UIScrollViewContentInsetAdjustmentNever;
    self.refreshControl=[UIRefreshControl new];
    [self.refreshControl addTarget:self action:@selector(reloadModules) forControlEvents:UIControlEventValueChanged];
    self.tableView.contentInset=UIEdgeInsetsMake(0,0,60,0);
}
-(void)message:(NSString *)title text:(NSString *)text {
    UIAlertController *a=[UIAlertController alertControllerWithTitle:title message:text preferredStyle:UIAlertControllerStyleAlert];
    [a addAction:[UIAlertAction actionWithTitle:@"好" style:UIAlertActionStyleDefault handler:nil]];
    [self presentViewController:a animated:YES completion:nil];
}
-(void)render {
    if(self.isViewLoaded)[self.tableView reloadData];
}
-(void)reloadModules {
    [self scanChecking:YES];
}
-(void)scanChecking:(BOOL)check {
    if(self.applying||self.nativeJobs)return;
    if(check)self.lastScan=NSProcessInfo.processInfo.systemUptime;
    self.scanning=YES;
    NSUUID *gen=NSUUID.UUID;
    self.generation=gen;
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY,0),^{
        NSArray *list=LCUScanModules(LCUModuleFolder());
        dispatch_async(dispatch_get_main_queue(),^{
            if(self.generation!=gen||self.applying)return;
            self.scanning=NO;
            [self.refreshControl endRefreshing];
            if(!list){[self nativeManagement];return;}
            NSArray *previous=self.modules;
            self.modules=list;
            NSDictionary *states=self.states.copy,*releases=self.releases.copy;
            [self.states removeAllObjects];[self.releases removeAllObjects];
            for(NSDictionary *m in list){
                if(![m[@"binding"] count])continue;
                NSString *name=m[@"name"];
                if(!check&&[previous containsObject:m]&&states[name]){
                    self.states[name]=states[name];
                    if(releases[name])self.releases[name]=releases[name];
                }else [self check:m];
            }
            [self render];
        });
    });
}
-(void)check:(NSDictionary *)m {
    NSDictionary *binding=m[@"binding"];
    NSString *name=m[@"name"];
    if(self.applying||!binding[@"source"]||[self.states[name] isEqual:@"检查中…"])return;
    JSValue *value=[self.js[@"moduleSource"] callWithArguments:@[binding[@"source"]]];
    NSURL *url=value.isObject?LCUSecureURL([value toDictionary][@"url"],nil):nil;
    if(!url)return;
    self.states[name]=@"检查中…";
    [self.releases removeObjectForKey:name];
    NSUUID *ticket=NSUUID.UUID;
    self.checks[name]=ticket;
    NSMutableURLRequest *request=[NSMutableURLRequest requestWithURL:url cachePolicy:NSURLRequestReloadIgnoringLocalCacheData timeoutInterval:20];
    [request setValue:@"LCAppUpdater" forHTTPHeaderField:@"User-Agent"];
    [[NSURLSession.sharedSession dataTaskWithRequest:request completionHandler:^(NSData *data,NSURLResponse *response,NSError *err){
        BOOL ok=!err&&[response.URL.scheme isEqual:@"https"]&&[(NSHTTPURLResponse *)response statusCode]==200&&data.length&&data.length<2000000;
        id json=ok?[NSJSONSerialization JSONObjectWithData:data options:0 error:NULL]:nil;
        dispatch_async(dispatch_get_main_queue(),^{
            if(self.checks[name]!=ticket)return;
            [self.checks removeObjectForKey:name];
            if(![self.modules containsObject:m])return;
            JSValue *release=[self.js[@"moduleRelease"] callWithArguments:@[binding,json?:NSNull.null]];
            NSDictionary *item=release.isObject?[release toDictionary]:nil;
            if(item)self.releases[name]=item;
            self.states[name]=item?([item[@"newer"] boolValue]?[NSString stringWithFormat:@"→ %@",item[@"version"]]:@"已是最新"):(ok?@"无匹配的正式版或校验值":@"检查失败，点击重试");
            [self render];
        });
    }] resume];
}
-(NSInteger)tableView:(UITableView *)table numberOfRowsInSection:(NSInteger)section {return self.modules.count;}
-(NSString *)tableView:(UITableView *)table titleForFooterInSection:(NSInteger)section {
    if(!self.modules)return @"正在读取全局模块…";
    return self.modules.count?@"下拉检查更新，长按管理更新源、查看日志或回退。请只绑定信任的发布者。更新后须完全退出并重启。":@"全局模块目录为空。";
}
-(UITableViewCell *)tableView:(UITableView *)table cellForRowAtIndexPath:(NSIndexPath *)path {
    UITableViewCell *cell=[table dequeueReusableCellWithIdentifier:@"module"];
    if(!cell)cell=[[UITableViewCell alloc] initWithStyle:UITableViewCellStyleSubtitle reuseIdentifier:@"module"];
    NSDictionary *m=self.modules[path.row];
    NSString *name=m[@"name"];
    UIListContentConfiguration *content=[UIListContentConfiguration subtitleCellConfiguration];
    content.text=m[@"kind"]?name:LCUClassicName(name).stringByDeletingPathExtension;
    content.textProperties.numberOfLines=1;
    content.image=[UIImage systemImageNamed:@"puzzlepiece.extension"];
    NSString *state=self.states[name]?:([m[@"uuid"] length]?@"设置更新源":m[@"problem"]);
    content.secondaryText=[NSString stringWithFormat:@"%@%@ %@",[name hasSuffix:@".disabled"]?@"已停用 · ":@"",m[@"binding"][@"version"]?:@"",state];
    content.secondaryTextProperties.color=UIColor.secondaryLabelColor;
    content.secondaryTextProperties.numberOfLines=0;
    cell.accessoryView=nil;
    if(m[@"kind"]){
        content.secondaryText=m[@"kind"];
        cell.contentConfiguration=content;
        cell.selectionStyle=[m[@"kind"] isEqual:@"内置加载器"]?UITableViewCellSelectionStyleNone:UITableViewCellSelectionStyleDefault;
        return cell;
    }
    cell.selectionStyle=UITableViewCellSelectionStyleDefault;
    cell.contentConfiguration=content;
    UIStackView *buttons=[UIStackView new];
    buttons.spacing=6;
    buttons.alignment=UIStackViewAlignmentCenter;
    BOOL newer=[self.releases[name][@"newer"] boolValue];
    if(newer&&[m[@"uuid"] length]){
        UIButtonConfiguration *style=[UIButtonConfiguration filledButtonConfiguration];
        style.title=@"更新";
        style.buttonSize=UIButtonConfigurationSizeSmall;
        style.contentInsets=NSDirectionalEdgeInsetsMake(7,10,7,10);
        style.cornerStyle=UIButtonConfigurationCornerStyleCapsule;
        UIButton *button=[UIButton buttonWithConfiguration:style primaryAction:nil];
        button.tag=path.row;
        button.accessibilityLabel=[NSString stringWithFormat:@"更新 %@",content.text];
        [button addTarget:self action:@selector(update:) forControlEvents:UIControlEventTouchUpInside];
        [buttons addArrangedSubview:button];
    }
    if([m[@"uuid"] length]){
        UISwitch *toggle=[UISwitch new];
        toggle.on=![name hasSuffix:@".disabled"];
        toggle.tag=path.row;
        toggle.accessibilityLabel=[NSString stringWithFormat:@"启用 %@",content.text];
        [toggle addTarget:self action:@selector(toggleModule:) forControlEvents:UIControlEventValueChanged];
        [buttons addArrangedSubview:toggle];
    }
    CGSize size=[buttons systemLayoutSizeFittingSize:UILayoutFittingCompressedSize];
    buttons.frame=CGRectMake(0,0,ceil(size.width),MAX(36,ceil(size.height)));
    cell.accessoryView=buttons;
    return cell;
}
-(void)toggleModule:(UISwitch *)sender {
    if(self.applying||self.nativeJobs||sender.tag<0||(NSUInteger)sender.tag>=self.modules.count){[self render];return;}
    NSDictionary *m=self.modules[sender.tag];
    BOOL enabled=sender.on;
    self.applying=YES;
    self.generation=NSUUID.UUID;
    [self updateControls];
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY,0),^{
        NSURL *target=LCUToggleTarget(LCUModuleFolder(),m,enabled);
        dispatch_async(dispatch_get_main_queue(),^{
            UIView *host=self.parentViewController.view;
            NSMutableArray<UISwitch *> *matches=[NSMutableArray new];
            if(target&&host.window&&self.onTweaksPage&&!self.nativeMode&&!self.nativeJobs)
                LCUFindModuleSwitches(host,self.view,LCUClassicName(m[@"name"]),matches);
            UISwitch *control=matches.count==1?matches.firstObject:nil;
            if(!control.enabled||control.on==enabled||!(control.allControlEvents&UIControlEventValueChanged)){
                self.applying=NO;
                [self updateControls];
                [self scanChecking:NO];
                if(target&&self.onTweaksPage&&host.window&&!self.nativeJobs){
                    [self nativeManagement];
                    [self showSigningNotice:@"请在原生列表切换此模块；若已有旧状态，请完全退出后重开。" color:UIColor.labelColor duration:5];
                }else if(!target){
                    self.deferredResult=@{@"title":@"未更改启停状态",@"text":@"模块已变化或同名文件已存在。"};[self showDeferredResult];
                }
                return;
            }
            [control setOn:enabled animated:NO];
            [control sendActionsForControlEvents:UIControlEventValueChanged];
            // 3.8.0's native handler moves the file synchronously, then replaces its list item.
            BOOL ok=[NSFileManager.defaultManager fileExistsAtPath:target.path]&&![NSFileManager.defaultManager fileExistsAtPath:[m[@"file"] path]];
            if(!ok)[control setOn:!enabled animated:NO];
            self.applying=NO;
            [self updateControls];
            [self scanChecking:NO];
            if(!ok){self.deferredResult=@{@"title":@"未确认启停变更",@"text":@"未检测到宿主完成切换，请在原生列表核对。"};[self showDeferredResult];}
        });
    });
}
-(void)configure:(NSDictionary *)m {
    NSDictionary *binding=m[@"binding"];
    UIAlertController *a=[UIAlertController alertControllerWithTitle:@"设置模块更新源" message:@"输入 GitHub 仓库或 HTTPS JSON 清单地址。版本应为已安装版本。第三栏可指定发行文件的基础名，不含版本号和 .dylib。" preferredStyle:UIAlertControllerStyleAlert];
    for(NSString *key in @[@"source",@"version",@"asset"]){
        [a addTextFieldWithConfigurationHandler:^(UITextField *field){
            field.autocorrectionType=UITextAutocorrectionTypeNo;
            field.autocapitalizationType=UITextAutocapitalizationTypeNone;
            field.placeholder=@{@"source":@"作者/仓库 或 https://…/latest.json",@"version":@"当前版本，如 1.0.0",@"asset":@"资产基础名，默认同仓库名"}[key];
            field.text=binding[key];
        }];
    }
    __weak UIAlertController *weakAlert=a;
    [a addAction:[UIAlertAction actionWithTitle:@"取消" style:UIAlertActionStyleCancel handler:nil]];
    [a addAction:[UIAlertAction actionWithTitle:@"保存并检查" style:UIAlertActionStyleDefault handler:^(UIAlertAction *action){
        NSArray<UITextField *> *fields=weakAlert.textFields;
        if(fields.count!=3)return;
        NSString *source=[fields[0].text stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet];
        NSString *version=[fields[1].text stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet];
        if(![self.js[@"moduleSource"] callWithArguments:@[source]].isObject||![self.js[@"compare"] callWithArguments:@[version,@"0"]].isNumber){
            [self message:@"请输入有效的源地址和数字版本号" text:@"例如 Kan9e/LCGridLayout 和 0.0.6"];return;
        }
        [NSUserDefaults.standardUserDefaults setObject:@{@"source":source,@"version":version,@"asset":fields[2].text?:@""} forKey:LCUBindingKey(m[@"uuid"])];
        [self reloadModules];
    }]];
    [self presentViewController:a animated:YES completion:nil];
}
-(void)update:(UIButton *)sender {
    if(sender.tag>=0&&(NSUInteger)sender.tag<self.modules.count)[self ask:self.modules[sender.tag] rollback:NO];
}
-(void)tableView:(UITableView *)table didSelectRowAtIndexPath:(NSIndexPath *)path {
    [table deselectRowAtIndexPath:path animated:YES];
    NSDictionary *m=self.modules[path.row];
    if(![m[@"uuid"] length]){
        if(![m[@"kind"] isEqual:@"内置加载器"])[self nativeManagement];
        return;
    }
    if(![m[@"binding"] count]){[self configure:m];return;}
    NSDictionary *r=self.releases[m[@"name"]];
    if([r[@"newer"] boolValue])[self ask:m rollback:NO];
    else if(r)[self notes:m];
    else {[self check:m];[self render];}
}
-(void)notes:(NSDictionary *)m {
    NSDictionary *release=self.releases[m[@"name"]];
    if(!release)return;
    UIViewController *vc=[UIViewController new];
    vc.title=[NSString stringWithFormat:@"v%@ 更新日志",release[@"version"]];
    UITextView *v=[UITextView new];
    v.editable=NO;
    v.font=[UIFont preferredFontForTextStyle:UIFontTextStyleBody];
    v.textContainerInset=UIEdgeInsetsMake(18,12,18,12);
    v.text=[release[@"notes"] length]?release[@"notes"]:@"发布者没有提供更新日志。";
    vc.view=v;
    vc.navigationItem.rightBarButtonItem=[[UIBarButtonItem alloc] initWithBarButtonSystemItem:UIBarButtonSystemItemDone target:self action:@selector(closeNotes)];
    [self presentViewController:[[UINavigationController alloc] initWithRootViewController:vc] animated:YES completion:nil];
}
-(void)closeNotes {
    [self.presentedViewController dismissViewControllerAnimated:YES completion:nil];
}
-(UIMenu *)moduleActions:(NSDictionary *)m {
        NSMutableArray *actions=[NSMutableArray new];
        NSDictionary *r=self.releases[m[@"name"]];
        [actions addObject:[UIAction actionWithTitle:@"签名" image:[UIImage systemImageNamed:@"signature"] identifier:nil handler:^(UIAction *action){[self apply:m release:nil rollback:NO];}]];
        if([m[@"binding"] count])[actions addObject:[UIAction actionWithTitle:@"检查更新" image:[UIImage systemImageNamed:@"arrow.clockwise"] identifier:nil handler:^(UIAction *action){[self check:m];[self render];}]];
        if([r[@"newer"] boolValue])[actions addObject:[UIAction actionWithTitle:@"立即更新" image:[UIImage systemImageNamed:@"arrow.down.circle"] identifier:nil handler:^(UIAction *action){[self ask:m rollback:NO];}]];
        if(r)[actions addObject:[UIAction actionWithTitle:@"更新日志" image:[UIImage systemImageNamed:@"doc.text"] identifier:nil handler:^(UIAction *action){[self notes:m];}]];
        [actions addObject:[UIAction actionWithTitle:@"设置更新源" image:[UIImage systemImageNamed:@"link"] identifier:nil handler:^(UIAction *action){[self configure:m];}]];
        if([m[@"previous"] length])[actions addObject:[UIAction actionWithTitle:@"回退上一版本" image:[UIImage systemImageNamed:@"arrow.uturn.backward"] identifier:nil handler:^(UIAction *action){[self ask:m rollback:YES];}]];
        return [UIMenu menuWithTitle:@"模块管理" children:actions];
}
static char LCUHostModuleKey;
-(UIContextMenuConfiguration *)tableView:(UITableView *)table contextMenuConfigurationForRowAtIndexPath:(NSIndexPath *)path point:(CGPoint)point {
    if(self.applying||self.nativeJobs||path.row>=self.modules.count)return nil;
    NSDictionary *m=self.modules[path.row];
    if([m[@"kind"] isEqual:@"内置加载器"])return nil;
    NSString *name=LCUClassicName(m[@"name"]);
    NSUInteger matches=0;
    for(NSDictionary *other in self.modules)if([LCUClassicName(other[@"name"]) isEqual:name])matches++;
    UIContextMenuConfiguration *native=matches==1?LCUHostMenu(self.parentViewController.view,self.view,name,NO):nil;
    if(native){objc_setAssociatedObject(native,&LCUHostModuleKey,m,OBJC_ASSOCIATION_RETAIN_NONATOMIC);return native;}
    return [UIContextMenuConfiguration configurationWithIdentifier:nil previewProvider:nil actionProvider:^UIMenu *(NSArray *suggestions){
        NSMutableArray *actions=[NSMutableArray new];
        if([m[@"uuid"] length])[actions addObjectsFromArray:[self moduleActions:m].children];
        [actions addObject:[UIAction actionWithTitle:@"前往原生列表长按" image:[UIImage systemImageNamed:@"list.bullet"] identifier:nil handler:^(UIAction *a){[self nativeManagement];}]];
        return [UIMenu menuWithTitle:name children:actions];
    }];
}
-(void)tableView:(UITableView *)table willDisplayContextMenuWithConfiguration:(UIContextMenuConfiguration *)config animator:(id<UIContextMenuInteractionAnimating>)animator {
    NSDictionary *m=objc_getAssociatedObject(config,&LCUHostModuleKey);
    if([m[@"uuid"] length]&&[self.modules containsObject:m])LCUAppendMenu(table.contextMenuInteraction,animator,[self moduleActions:m]);
}
-(void)ask:(NSDictionary *)m rollback:(BOOL)rollback {
    if(self.applying)return;
    NSDictionary *release=self.releases[m[@"name"]];
    if(!rollback&&![release[@"newer"] boolValue])return;
    NSString *details=rollback?@"将使用当前证书重新签名并恢复上次备份。":[NSString stringWithFormat:@"%@ → %@\n%@\n%@\n来自 %@\n模块将作为宿主代码运行。",m[@"binding"][@"version"],release[@"version"],m[@"binding"][@"source"],release[@"name"],[NSURL URLWithString:release[@"url"]].host];
    UIAlertController *a=[UIAlertController alertControllerWithTitle:m[@"name"] message:details preferredStyle:UIAlertControllerStyleAlert];
    [a addAction:[UIAlertAction actionWithTitle:@"取消" style:UIAlertActionStyleCancel handler:nil]];
    [a addAction:[UIAlertAction actionWithTitle:rollback?@"确认回退":@"信任并更新" style:UIAlertActionStyleDefault handler:^(UIAlertAction *action){
        [self apply:m release:release rollback:rollback];
    }]];
    [self presentViewController:a animated:YES completion:nil];
}
-(void)showDeferredResult {
    NSDictionary *r=self.deferredResult;
    if(!r||!self.parentViewController||!self.viewIfLoaded.window||self.presentedViewController||self.moduleWindow.rootViewController.presentedViewController)return;
    self.deferredResult=nil;
    if([r[@"sign"] boolValue])[self presentSigningResultFrom:self title:r[@"title"] text:r[@"text"]];
    else [self message:r[@"title"] text:r[@"text"]];
}
-(void)apply:(NSDictionary *)m release:(NSDictionary *)release rollback:(BOOL)rollback {
    if(self.applying||self.nativeJobs||![self.modules containsObject:m])return;
    BOOL resign=!rollback&&!release;
    self.applying=YES;
    self.generation=NSUUID.UUID;
    [self updateControls];
    [self showSigningNotice:resign?@"正在重新签名…":rollback?@"正在恢复备份…":@"正在下载并签名…" color:UIColor.labelColor duration:0];
    LCUInstallResult done=^(NSString *error){
        dispatch_async(dispatch_get_main_queue(),^{
            self.applying=NO;
            [self.notice removeFromSuperview];
            [self updateControls];
            [self reloadModules];
            if(resign){
                NSString *message=[NSString stringWithFormat:@"%@ 已重新签名。请完全退出并重新打开 LiveContainer 后生效。",m[@"name"]];
                self.deferredResult=@{@"sign":@YES,@"title":error?@"签名失败":@"签名成功",@"text":error?:message};
            }else{
                self.deferredResult=@{@"title":error?@"未替换模块":@"重启后生效",@"text":error?:@"旧版已备份。请完全退出 LiveContainer 后重新打开。"};
            }
            [self showDeferredResult];
        });
    };
    if(resign){
        dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY,0),^{
            LCUInstallModule(m,nil,LCUModuleData(m[@"file"]),m[@"hash"],LCUResign,done);
        });
        return;
    }
    if(rollback){
        dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY,0),^{
            NSData *backup=LCUModuleData(LCUBackup(m[@"name"],m[@"previous"]));
            LCUInstallModule(m,LCUBinding(LCUInspect(backup),m[@"name"]),backup,m[@"previous"],LCURollback,done);
        });
        return;
    }
    NSURL *url=LCUSecureURL(release[@"url"],nil);
    if(!url){done(@"无效的下载地址。");return;}
    NSMutableDictionary *binding=[m[@"binding"] mutableCopy];
    binding[@"version"]=release[@"version"];
    NSURLRequest *req=[NSURLRequest requestWithURL:url cachePolicy:NSURLRequestReloadIgnoringLocalCacheData timeoutInterval:60];
    [[NSURLSession.sharedSession downloadTaskWithRequest:req completionHandler:^(NSURL *temp,NSURLResponse *response,NSError *error){
        if(!temp||error||![response.URL.scheme isEqual:@"https"]||[(NSHTTPURLResponse *)response statusCode]!=200){done(error.localizedDescription?:@"模块下载失败。");return;}
        LCUInstallModule(m,binding,LCUModuleData(temp),release[@"hash"],LCUUpgrade,done);
    }] resume];
}
@end
