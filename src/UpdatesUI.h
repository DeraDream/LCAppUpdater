#import <UIKit/UIKit.h>

@interface LCUUpdatesSheet : UITableViewController
@property(copy) NSArray *items;
@property(copy) NSDictionary *installed;
@property(copy) void (^choose)(NSArray *);
@end

@implementation LCUUpdatesSheet
-(void)viewDidLoad {
    [super viewDidLoad];
    self.title=[NSString stringWithFormat:@"可用更新 (%lu)",(unsigned long)self.items.count];
    self.navigationItem.rightBarButtonItem=[[UIBarButtonItem alloc] initWithBarButtonSystemItem:UIBarButtonSystemItemClose target:self action:@selector(closeSheet)];
    self.tableView.rowHeight=UITableViewAutomaticDimension;
    self.tableView.estimatedRowHeight=78;
    UIView *footer=[[UIView alloc] initWithFrame:CGRectMake(0,0,self.tableView.bounds.size.width,72)];
    UIButtonConfiguration *style=[UIButtonConfiguration filledButtonConfiguration];
    style.title=@"全部更新";
    style.cornerStyle=UIButtonConfigurationCornerStyleLarge;
    UIButton *all=[UIButton buttonWithConfiguration:style primaryAction:nil];
    all.frame=CGRectInset(footer.bounds,20,12);
    all.autoresizingMask=UIViewAutoresizingFlexibleWidth;
    [all addTarget:self action:@selector(updateAll) forControlEvents:UIControlEventTouchUpInside];
    [footer addSubview:all];
    self.tableView.tableFooterView=footer;
}
-(void)closeSheet { [self dismissViewControllerAnimated:YES completion:nil]; }
-(void)submit:(NSArray *)selection {
    void (^callback)(NSArray *)=self.choose;
    if(!callback)return;
    self.choose=nil;
    [self dismissViewControllerAnimated:YES completion:^{callback(selection);}];
}
-(void)updateAll {[self submit:self.items];}
-(void)updateOne:(UIButton *)button {[self submit:@[self.items[button.tag]]];}
-(NSInteger)tableView:(UITableView *)table numberOfRowsInSection:(NSInteger)section {return self.items.count;}
-(NSString *)tableView:(UITableView *)table titleForFooterInSection:(NSInteger)section {
    return @"请核对下载域名，覆盖时选择原应用的 .app 项。重要数据请先备份。";
}
-(UITableViewCell *)tableView:(UITableView *)table cellForRowAtIndexPath:(NSIndexPath *)path {
    UITableViewCell *cell=[table dequeueReusableCellWithIdentifier:@"update"];
    if(!cell){
        cell=[[UITableViewCell alloc] initWithStyle:UITableViewCellStyleSubtitle reuseIdentifier:@"update"];
        cell.selectionStyle=UITableViewCellSelectionStyleNone;
        UIButtonConfiguration *style=[UIButtonConfiguration tintedButtonConfiguration];
        style.title=@"更新";
        style.cornerStyle=UIButtonConfigurationCornerStyleCapsule;
        UIButton *btn=[UIButton buttonWithConfiguration:style primaryAction:nil];
        [btn sizeToFit];
        [btn addTarget:self action:@selector(updateOne:) forControlEvents:UIControlEventTouchUpInside];
        cell.accessoryView=btn;
    }
    NSDictionary *r=self.items[path.row];
    UIListContentConfiguration *info=[UIListContentConfiguration subtitleCellConfiguration];
    info.text=r[@"name"];
    info.secondaryText=[NSString stringWithFormat:@"%@ → %@\n%@",self.installed[r[@"id"]],r[@"version"],[NSURL URLWithString:r[@"url"]].host];
    info.secondaryTextProperties.numberOfLines=0;
    info.secondaryTextProperties.color=UIColor.secondaryLabelColor;
    info.directionalLayoutMargins=NSDirectionalEdgeInsetsMake(12,16,12,8);
    cell.contentConfiguration=info;
    cell.accessoryView.tag=path.row;
    cell.accessoryView.accessibilityLabel=[@"更新 " stringByAppendingString:r[@"name"]];
    return cell;
}
@end

@interface LCUUpdateRow : UIButton
@property(strong) UILabel *caption;
@property(strong) UIProgressView *progress;
@end
@implementation LCUUpdateRow
-(instancetype)initWithFrame:(CGRect)frame {
    if((self=[super initWithFrame:frame])){
        self.backgroundColor=UIColor.secondarySystemBackgroundColor;
        self.tintColor=UIColor.systemBlueColor;
        _caption=[UILabel new];
        _caption.font=[UIFont systemFontOfSize:14 weight:UIFontWeightMedium];
        _caption.textColor=UIColor.systemBlueColor;
        _caption.lineBreakMode=NSLineBreakByTruncatingMiddle;
        _caption.translatesAutoresizingMaskIntoConstraints=NO;
        [self addSubview:_caption];
        _progress=[[UIProgressView alloc] initWithProgressViewStyle:UIProgressViewStyleDefault];
        _progress.userInteractionEnabled=NO;
        _progress.hidden=YES;
        _progress.translatesAutoresizingMaskIntoConstraints=NO;
        [self addSubview:_progress];
        UIImageView *arrow=[[UIImageView alloc] initWithImage:[UIImage systemImageNamed:@"chevron.right" withConfiguration:[UIImageSymbolConfiguration configurationWithPointSize:11 weight:UIImageSymbolWeightSemibold]]];
        arrow.tintColor=UIColor.tertiaryLabelColor;
        arrow.translatesAutoresizingMaskIntoConstraints=NO;
        [self addSubview:arrow];
        [NSLayoutConstraint activateConstraints:@[
            [_progress.leadingAnchor constraintEqualToAnchor:self.leadingAnchor constant:16],
            [_progress.trailingAnchor constraintEqualToAnchor:self.trailingAnchor constant:-16],
            [_progress.bottomAnchor constraintEqualToAnchor:self.bottomAnchor constant:-1],
            [_caption.leadingAnchor constraintEqualToAnchor:self.leadingAnchor constant:16],
            [_caption.centerYAnchor constraintEqualToAnchor:self.centerYAnchor],
            [_caption.trailingAnchor constraintEqualToAnchor:arrow.leadingAnchor constant:-8],
            [arrow.trailingAnchor constraintEqualToAnchor:self.trailingAnchor constant:-16],
            [arrow.widthAnchor constraintEqualToConstant:9],
            [arrow.centerYAnchor constraintEqualToAnchor:self.centerYAnchor]
        ]];
    }
    return self;
}
-(void)setHighlighted:(BOOL)value {
    [super setHighlighted:value];
    self.backgroundColor=value?UIColor.systemFillColor:UIColor.secondarySystemBackgroundColor;
}
@end
@protocol LCUGridLayout
-(UIScrollView *)spacesPager;
-(UISearchBar *)search;
-(UILabel *)titleLabel;
-(BOOL)draggingCell;
-(BOOL)nativeMode;
@end

static const CGFloat rowHeight=34;
static char gridRowKey;
static BOOL installRowLayout(void){
    static BOOL ready;
    if(ready)return YES;
    Class cls=NSClassFromString(@"LGGridController");
    SEL layout=NSSelectorFromString(@"lgLayoutContentWithWidth:height:top:safe:");
    Method method=class_getInstanceMethod(cls,layout);
    if(!method||method_getNumberOfArguments(method)!=6)return NO;
    for(NSString *name in @[@"spacesPager",@"search",@"titleLabel",@"draggingCell",@"nativeMode"])
        if(![cls instancesRespondToSelector:NSSelectorFromString(name)])return NO;
    char type[128];
    for(unsigned i=2;i<6;i++){
        method_getArgumentType(method,i,type,sizeof(type));
        if(strcmp(type,i==5?@encode(UIEdgeInsets):@encode(CGFloat)))return NO;
    }
    typedef void (*Layout)(id,SEL,CGFloat,CGFloat,CGFloat,UIEdgeInsets);
    Layout original=(Layout)method_getImplementation(method);
    IMP hook=imp_implementationWithBlock(^(UIViewController<LCUGridLayout> *grid,CGFloat w,CGFloat h,CGFloat top,UIEdgeInsets safe){
        UIView *row=objc_getAssociatedObject(grid,&gridRowKey);
        // Change the input once so the pager, page control and drag viewport stay aligned.
        CGFloat space=row&&!grid.nativeMode?rowHeight:0;
        original(grid,layout,w,h,top+space,safe);
        if(!space)return;
        grid.titleLabel.frame=CGRectOffset(grid.titleLabel.frame,0,-space);
        grid.search.frame=CGRectOffset(grid.search.frame,0,-space);
        row.frame=CGRectMake(0,CGRectGetMinY(grid.spacesPager.frame)-space,w,space);
    });
    class_replaceMethod(cls,layout,hook,method_getTypeEncoding(method));
    ready=YES;
    return YES;
}

static UIViewController<LCUGridLayout> *visibleGrid(UIView *v){
    if(v.hidden||v.alpha<0.01)return nil;
    UIResponder *owner=v.nextResponder;
    if([owner isKindOfClass:NSClassFromString(@"LGGridController")]&&![(id<LCUGridLayout>)owner nativeMode])return (id)owner;
    for(UIView *child in v.subviews){
        UIViewController<LCUGridLayout> *grid=visibleGrid(child);
        if(grid)return grid;
    }
    return nil;
}
static UIScrollView *nativeList(UIView *v){
    if(v.hidden||v.alpha<0.01)return nil;
    if([NSStringFromClass(v.class) hasSuffix:@"LCAppBannerRootView"]){
        for(UIView *p=v.superview;p;p=p.superview)
            if([p isKindOfClass:UIScrollView.class]&&p.bounds.size.height>100)return (id)p;
    }
    for(UIView *child in v.subviews){
        UIScrollView *found=nativeList(child);
        if(found)return found;
    }
    return nil;
}

@interface LCURowHost : NSObject
@property(strong) LCUUpdateRow *row;
@property(weak) UIViewController<LCUGridLayout> *grid;
@property(weak) UIScrollView *list;
@property CGFloat baseTop;
@end
@implementation LCURowHost
-(void)sync:(UIWindow *)window label:(NSString *)label {
    UIViewController<LCUGridLayout> *grid=label.length&&installRowLayout()?visibleGrid(window):nil;
    UIScrollView *list=label.length&&!grid?nativeList(window):nil;
    if(self.grid.draggingCell||grid.draggingCell)return;
    if(!grid&&!list&&!self.grid&&!self.list){[self.row removeFromSuperview];return;}
    if(self.grid!=grid||self.list!=list||!label.length){
        [self.row removeFromSuperview];
        if(self.grid){
            objc_setAssociatedObject(self.grid,&gridRowKey,nil,OBJC_ASSOCIATION_ASSIGN);
            [self.grid.viewIfLoaded setNeedsLayout];
        }
        if(self.list){
            UIEdgeInsets inset=self.list.contentInset;
            if(fabs(inset.top-self.baseTop-rowHeight)<0.5){
                inset.top=self.baseTop;
                self.list.contentInset=inset;
                if(self.list.contentOffset.y < -self.list.adjustedContentInset.top)
                    self.list.contentOffset=CGPointMake(self.list.contentOffset.x,-self.list.adjustedContentInset.top);
            }
        }
        self.grid=grid;
        self.list=list;
    }
    if(!label.length)return;
    self.row.caption.text=label;
    self.row.accessibilityLabel=label;
    if(grid){
        UIView *panel=grid.spacesPager.superview;
        if(panel&&self.row.superview!=panel){
            objc_setAssociatedObject(grid,&gridRowKey,self.row,OBJC_ASSOCIATION_RETAIN_NONATOMIC);
            [panel addSubview:self.row];
            [grid.view setNeedsLayout];
            [grid.view layoutIfNeeded];
        }
    }else if(list){
        // A negative content coordinate scrolls with the native list, below its search header.
        UIEdgeInsets inset=list.contentInset;
        if(self.row.superview!=list||fabs(inset.top-self.baseTop)<0.5){
            BOOL atTop=list.contentOffset.y<=-list.adjustedContentInset.top+1;
            self.baseTop=inset.top;
            inset.top+=rowHeight;
            list.contentInset=inset;
            if(atTop)list.contentOffset=CGPointMake(list.contentOffset.x,-list.adjustedContentInset.top);
            [list addSubview:self.row];
        }
        self.row.frame=CGRectMake(0,-rowHeight,list.bounds.size.width,rowHeight);
    }
}
@end
