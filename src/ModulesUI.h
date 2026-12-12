#import "ModuleFiles.h"

@interface LCUModuleManager : UITableViewController
@property(strong) JSContext *js;
@property(copy) NSArray *modules;
@property(strong) NSMutableDictionary *releases,*states;
@property(strong) UIButton *entry;
@property(strong) NSUUID *generation;
@property BOOL applying;
@property NSTimeInterval lastScan;
@end

@implementation LCUModuleManager
-(instancetype)initWithJS:(JSContext *)js {
    if((self=[super initWithStyle:UITableViewStyleInsetGrouped])){
        _js=js;
        _states=[NSMutableDictionary new];
        _releases=[NSMutableDictionary new];
        UIButtonConfiguration *c=[UIButtonConfiguration filledButtonConfiguration];
        c.cornerStyle=UIButtonConfigurationCornerStyleCapsule;
        c.image=[UIImage systemImageNamed:@"arrow.triangle.2.circlepath"];
        c.imagePadding=5;
        c.title=@"模块更新";
        _entry=[UIButton buttonWithConfiguration:c primaryAction:nil];
        [_entry addTarget:self action:@selector(open) forControlEvents:UIControlEventTouchUpInside];
    }
    return self;
}
-(void)sync:(UITabBar *)bar {
    if(!bar.window||bar.items.count<4||bar.selectedItem!=bar.items[2]){[self.entry removeFromSuperview];return;}
    UIView *host=bar.window.rootViewController.view;
    CGRect f=[bar convertRect:bar.bounds toView:host];
    CGFloat bottom=CGRectGetMinY(f);
    if(bottom<100||bottom>host.bounds.size.height)bottom=host.bounds.size.height-host.safeAreaInsets.bottom-62;
    self.entry.frame=CGRectMake(host.bounds.size.width-154,bottom-49,138,40);
    if(self.entry.superview!=host){
        [host addSubview:self.entry];
        if(!self.applying&&(!self.modules||NSProcessInfo.processInfo.systemUptime-self.lastScan>1800))[self reloadModules];
    }
}
-(void)open {
    UIViewController *host=self.entry.window.rootViewController;
    if(!host||host.presentedViewController||self.parentViewController)return;
    UINavigationController *nav=[[UINavigationController alloc] initWithRootViewController:self];
    nav.modalPresentationStyle=UIModalPresentationPageSheet;
    [host presentViewController:nav animated:YES completion:nil];
    if(!self.applying&&NSProcessInfo.processInfo.systemUptime-self.lastScan>10)[self reloadModules];
}
-(void)viewDidLoad {
    [super viewDidLoad];
    self.title=@"模块更新";
    self.navigationItem.leftBarButtonItem=[[UIBarButtonItem alloc] initWithBarButtonSystemItem:UIBarButtonSystemItemRefresh target:self action:@selector(reloadModules)];
    self.navigationItem.rightBarButtonItem=[[UIBarButtonItem alloc] initWithBarButtonSystemItem:UIBarButtonSystemItemClose target:self action:@selector(close)];
    self.tableView.rowHeight=UITableViewAutomaticDimension;
}
-(void)close {if(!self.applying)[self dismissViewControllerAnimated:YES completion:nil];}
-(void)message:(NSString *)title text:(NSString *)text {
    UIAlertController *a=[UIAlertController alertControllerWithTitle:title message:text preferredStyle:UIAlertControllerStyleAlert];
    [a addAction:[UIAlertAction actionWithTitle:@"好" style:UIAlertActionStyleDefault handler:nil]];
    [self presentViewController:a animated:YES completion:nil];
}
-(void)render {
    NSUInteger count=0;
    for(NSDictionary *r in self.releases.allValues)if([r[@"newer"] boolValue])count++;
    UIButtonConfiguration *c=self.entry.configuration;
    c.title=count?[NSString stringWithFormat:@"模块更新 %lu",(unsigned long)count]:@"模块更新";
    self.entry.configuration=c;
    if(self.isViewLoaded)[self.tableView reloadData];
}
-(void)reloadModules {
    if(self.applying)return;
    self.lastScan=NSProcessInfo.processInfo.systemUptime;
    NSUUID *gen=NSUUID.UUID;
    self.generation=gen;
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY,0),^{
        NSArray *list=LCUScanModules();
        dispatch_async(dispatch_get_main_queue(),^{
            if(self.generation!=gen||self.applying)return;
            self.modules=list;
            [self.states removeAllObjects];
            [self.releases removeAllObjects];
            for(NSDictionary *m in list)if([m[@"binding"] count])[self check:m];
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
    NSUUID *gen=self.generation;
    NSMutableURLRequest *request=[NSMutableURLRequest requestWithURL:url cachePolicy:NSURLRequestReloadIgnoringLocalCacheData timeoutInterval:20];
    [request setValue:@"LCAppUpdater" forHTTPHeaderField:@"User-Agent"];
    [[NSURLSession.sharedSession dataTaskWithRequest:request completionHandler:^(NSData *data,NSURLResponse *response,NSError *err){
        BOOL ok=!err&&[response.URL.scheme isEqual:@"https"]&&[(NSHTTPURLResponse *)response statusCode]==200&&data.length&&data.length<2000000;
        id json=ok?[NSJSONSerialization JSONObjectWithData:data options:0 error:NULL]:nil;
        dispatch_async(dispatch_get_main_queue(),^{
            if(gen!=self.generation)return;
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
    return self.modules.count?@"仅检查全局 Tweaks 中的独立 dylib。长按管理更新源、查看日志或回退。模块能访问宿主数据，请只绑定信任的发布者。更新后须完全退出并重启。":@"未发现全局 dylib 模块。";
}
-(UITableViewCell *)tableView:(UITableView *)table cellForRowAtIndexPath:(NSIndexPath *)path {
    UITableViewCell *cell=[table dequeueReusableCellWithIdentifier:@"module"];
    if(!cell)cell=[[UITableViewCell alloc] initWithStyle:UITableViewCellStyleSubtitle reuseIdentifier:@"module"];
    NSDictionary *m=self.modules[path.row];
    NSString *name=m[@"name"];
    UIListContentConfiguration *content=[UIListContentConfiguration subtitleCellConfiguration];
    content.text=LCUClassicName(name).stringByDeletingPathExtension;
    content.image=[UIImage systemImageNamed:@"puzzlepiece.extension"];
    NSString *state=self.states[name]?:([m[@"uuid"] length]?@"设置更新源":m[@"problem"]);
    content.secondaryText=[NSString stringWithFormat:@"%@%@ %@",[name hasSuffix:@".disabled"]?@"已停用 · ":@"",m[@"binding"][@"version"]?:@"",state];
    content.secondaryTextProperties.color=UIColor.secondaryLabelColor;
    content.secondaryTextProperties.numberOfLines=0;
    cell.contentConfiguration=content;
    cell.accessoryView=nil;
    if([self.releases[name][@"newer"] boolValue]){
        UIButtonConfiguration *style=[UIButtonConfiguration tintedButtonConfiguration];
        style.title=@"更新";
        style.cornerStyle=UIButtonConfigurationCornerStyleCapsule;
        UIButton *button=[UIButton buttonWithConfiguration:style primaryAction:nil];
        button.tag=path.row;
        [button sizeToFit];
        [button addTarget:self action:@selector(update:) forControlEvents:UIControlEventTouchUpInside];
        cell.accessoryView=button;
    }
    return cell;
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
    if(![m[@"uuid"] length])return;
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
    [self.navigationController pushViewController:vc animated:YES];
}
-(UIContextMenuConfiguration *)tableView:(UITableView *)table contextMenuConfigurationForRowAtIndexPath:(NSIndexPath *)path point:(CGPoint)point {
    NSDictionary *m=self.modules[path.row];
    if(![m[@"uuid"] length]||self.applying)return nil;
    return [UIContextMenuConfiguration configurationWithIdentifier:nil previewProvider:nil actionProvider:^UIMenu *(NSArray<UIMenuElement *> *suggestions){
        NSMutableArray *actions=[NSMutableArray new];
        NSDictionary *r=self.releases[m[@"name"]];
        if([m[@"binding"] count])[actions addObject:[UIAction actionWithTitle:@"检查更新" image:[UIImage systemImageNamed:@"arrow.clockwise"] identifier:nil handler:^(UIAction *action){[self check:m];[self render];}]];
        if([r[@"newer"] boolValue])[actions addObject:[UIAction actionWithTitle:@"立即更新" image:[UIImage systemImageNamed:@"arrow.down.circle"] identifier:nil handler:^(UIAction *action){[self ask:m rollback:NO];}]];
        if(r)[actions addObject:[UIAction actionWithTitle:@"更新日志" image:[UIImage systemImageNamed:@"doc.text"] identifier:nil handler:^(UIAction *action){[self notes:m];}]];
        [actions addObject:[UIAction actionWithTitle:@"设置更新源" image:[UIImage systemImageNamed:@"link"] identifier:nil handler:^(UIAction *action){[self configure:m];}]];
        if([m[@"previous"] length])[actions addObject:[UIAction actionWithTitle:@"回退上一版本" image:[UIImage systemImageNamed:@"arrow.uturn.backward"] identifier:nil handler:^(UIAction *action){[self ask:m rollback:YES];}]];
        return [UIMenu menuWithTitle:m[@"binding"][@"source"]?:m[@"name"] children:actions];
    }];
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
-(void)apply:(NSDictionary *)m release:(NSDictionary *)release rollback:(BOOL)rollback {
    if(self.applying)return;
    self.applying=YES;
    self.generation=NSUUID.UUID;
    self.navigationController.modalInPresentation=YES;
    self.navigationItem.leftBarButtonItem.enabled=NO;
    self.navigationItem.rightBarButtonItem.enabled=NO;
    self.tableView.userInteractionEnabled=NO;
    self.title=rollback?@"正在恢复备份…":@"正在下载并签名…";
    LCUInstallResult done=^(NSString *error){
        dispatch_async(dispatch_get_main_queue(),^{
            self.applying=NO;
            self.navigationController.modalInPresentation=NO;
            self.navigationItem.leftBarButtonItem.enabled=YES;
            self.navigationItem.rightBarButtonItem.enabled=YES;
            self.tableView.userInteractionEnabled=YES;
            self.title=@"模块更新";
            [self reloadModules];
            [self message:error?@"未替换模块":@"重启后生效" text:error?:@"旧版已备份。请完全退出 LiveContainer 后重新打开。"];
        });
    };
    if(rollback){
        dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY,0),^{
            NSData *backup=LCUModuleData(LCUBackup(m[@"name"],m[@"previous"]));
            LCUInstallModule(m,LCUBinding(LCUInspect(backup),m[@"name"]),backup,m[@"previous"],YES,done);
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
        LCUInstallModule(m,binding,LCUModuleData(temp),release[@"hash"],NO,done);
    }] resume];
}
@end
