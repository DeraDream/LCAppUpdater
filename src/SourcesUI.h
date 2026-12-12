#import <UIKit/UIKit.h>
#import <ImageIO/ImageIO.h>

static NSURL *LCUSecureURL(id value, NSURL *base){
    if(![value isKindOfClass:NSString.class]||![value length])return nil;
    NSURL *url=[NSURL URLWithString:value relativeToURL:base].absoluteURL;
    return [url.scheme.lowercaseString isEqual:@"https"]&&url.host.length&&!url.user&&!url.password?url:nil;
}
@interface LCUSourceIcon : UIImageView
@property(strong) NSURLSessionDataTask *request;
@property(copy) NSString *location;
@end
@implementation LCUSourceIcon
-(void)loadIcon:(NSString *)location {
    static NSCache *cache;
    if(!cache){cache=[NSCache new];cache.countLimit=128;}
    [self.request cancel];
    self.location=location;
    self.clipsToBounds=YES;
    self.layer.cornerCurve=kCACornerCurveContinuous;
    self.layer.cornerRadius=11;
    self.backgroundColor=UIColor.tertiarySystemFillColor;
    self.contentMode=UIViewContentModeScaleAspectFit;
    self.image=[UIImage systemImageNamed:@"shippingbox"];
    NSURL *url=LCUSecureURL(location,nil);
    if(!url)return;
    UIImage *saved=[cache objectForKey:location];
    if(saved){self.image=saved;return;}
    __weak typeof(self) weakSelf=self;
    self.request=[NSURLSession.sharedSession dataTaskWithURL:url completionHandler:^(NSData *data,NSURLResponse *resp,NSError *error){
        if(error||!data.length||data.length>5000000||![resp.URL.scheme isEqual:@"https"])return;
        CGImageSourceRef src=CGImageSourceCreateWithData((__bridge CFDataRef)data,NULL);
        if(!src)return;
        NSDictionary *options=@{(__bridge NSString *)kCGImageSourceCreateThumbnailFromImageAlways:@YES,
            (__bridge NSString *)kCGImageSourceThumbnailMaxPixelSize:@160};
        CGImageRef thumbnail=CGImageSourceCreateThumbnailAtIndex(src,0,(__bridge CFDictionaryRef)options);
        CFRelease(src);
        if(!thumbnail)return;
        UIImage *image=[UIImage imageWithCGImage:thumbnail];
        CGImageRelease(thumbnail);
        [cache setObject:image forKey:location];
        dispatch_async(dispatch_get_main_queue(),^{
            if([weakSelf.location isEqual:location])weakSelf.image=image;
        });
    }];
    [self.request resume];
}
@end

@interface LCUTile : UICollectionViewCell
@property(strong) LCUSourceIcon *icon;
@property(strong) UILabel *nameLabel,*countLabel;
@property(strong) UIButton *badge;
@end
@implementation LCUTile
-(instancetype)initWithFrame:(CGRect)frame {
    if((self=[super initWithFrame:frame])){
        self.contentView.backgroundColor=UIColor.secondarySystemBackgroundColor;
        self.contentView.layer.cornerRadius=20;
        self.contentView.layer.cornerCurve=kCACornerCurveContinuous;
        _icon=[LCUSourceIcon new];
        _nameLabel=[UILabel new];
        _countLabel=[UILabel new];
        _countLabel.textColor=UIColor.secondaryLabelColor;
        _nameLabel.font=[UIFont systemFontOfSize:13 weight:UIFontWeightSemibold];
        _countLabel.font=[UIFont systemFontOfSize:11];
        _countLabel.textAlignment=_nameLabel.textAlignment=NSTextAlignmentCenter;
        _badge=[UIButton buttonWithType:UIButtonTypeCustom];
        _badge.backgroundColor=UIColor.systemBlueColor;
        _badge.titleLabel.font=[UIFont boldSystemFontOfSize:11];
        _badge.layer.cornerRadius=10;
        for(UIView *v in @[_icon,_nameLabel,_countLabel,_badge])[self.contentView addSubview:v];
    }
    return self;
}
-(void)layoutSubviews {
    [super layoutSubviews];
    CGFloat w=self.bounds.size.width,h=self.bounds.size.height,d=MIN(50,h-54);
    self.icon.frame=CGRectMake((w-d)/2,10,d,d);
    self.nameLabel.frame=CGRectMake(5,h-41,w-10,19);
    self.countLabel.frame=CGRectMake(4,h-22,w-8,15);
    self.badge.frame=CGRectMake(w-36,6,30,20);
}
@end

@interface LCUAppCell : UITableViewCell
@property(strong) LCUSourceIcon *appIcon;
@end
@implementation LCUAppCell
-(void)layoutSubviews {
    [super layoutSubviews];
    self.appIcon.frame=CGRectMake(12,(self.bounds.size.height-42)/2,42,42);
}
@end

@interface LCUSourceSheet : UITableViewController
@property(copy) NSArray *items;
@property(copy) NSString *sourceURL;
@property(copy) void (^performItem)(NSDictionary *);
@property BOOL updatesOnly;
@end
@implementation LCUSourceSheet
-(void)viewDidLoad {
    [super viewDidLoad];
    self.navigationItem.rightBarButtonItem=[[UIBarButtonItem alloc] initWithBarButtonSystemItem:UIBarButtonSystemItemClose target:self action:@selector(close)];
    self.tableView.rowHeight=UITableViewAutomaticDimension;
    self.tableView.estimatedRowHeight=76;
}
-(void)close {[self dismissViewControllerAnimated:YES completion:nil];}
-(NSInteger)tableView:(UITableView *)table numberOfRowsInSection:(NSInteger)section {return self.items.count;}
-(NSString *)tableView:(UITableView *)table titleForFooterInSection:(NSInteger)section {
    return self.items.count?@"点按应用查看详情和版本记录。更新仅使用当前源。":(self.updatesOnly?@"已无可用更新":@"此源暂无应用");
}
-(void)choose:(UIButton *)sender {
    if(sender.tag<0||(NSUInteger)sender.tag>=self.items.count)return;
    NSDictionary *item=self.items[sender.tag];
    BOOL remove=[item[@"action"] isEqual:@"remove"];
    NSString *title=[NSString stringWithFormat:@"%@ %@",sender.configuration.title,item[@"name"]];
    NSString *message=remove?@"将前往 App 页确认卸载。其他源中对应的同一应用也会变为未安装。":[NSString stringWithFormat:@"%@\n版本 %@\n下载自 %@\n请核对来源并备份重要数据。",item[@"id"],item[@"version"],[NSURL URLWithString:item[@"url"]].host];
    UIAlertController *alert=[UIAlertController alertControllerWithTitle:title message:message preferredStyle:UIAlertControllerStyleAlert];
    [alert addAction:[UIAlertAction actionWithTitle:@"取消" style:UIAlertActionStyleCancel handler:nil]];
    [alert addAction:[UIAlertAction actionWithTitle:remove?@"前往确认":@"继续" style:remove?UIAlertActionStyleDestructive:UIAlertActionStyleDefault handler:^(UIAlertAction *action){
        void (^callback)(NSDictionary *)=self.performItem;
        [self.navigationController.presentingViewController dismissViewControllerAnimated:YES completion:^{if(callback)callback(item);}];
    }]];
    [self presentViewController:alert animated:YES completion:nil];
}
-(UITableViewCell *)tableView:(UITableView *)table cellForRowAtIndexPath:(NSIndexPath *)path {
    LCUAppCell *cell=[table dequeueReusableCellWithIdentifier:@"app"];
    if(!cell){
        cell=[[LCUAppCell alloc] initWithStyle:UITableViewCellStyleDefault reuseIdentifier:@"app"];
        cell.appIcon=[LCUSourceIcon new];
        [cell addSubview:cell.appIcon];
        UIButton *btn=[UIButton buttonWithType:UIButtonTypeSystem];
        [btn addTarget:self action:@selector(choose:) forControlEvents:UIControlEventTouchUpInside];
        cell.accessoryView=btn;
    }
    NSDictionary *item=self.items[path.row];
    NSString *state=item[@"action"],*v=item[@"installed"],*remote=item[@"version"];
    BOOL remove=[state isEqual:@"remove"],update=[state isEqual:@"update"];
    UIListContentConfiguration *info=[UIListContentConfiguration subtitleCellConfiguration];
    info.text=item[@"name"];
    NSString *version=update?[NSString stringWithFormat:@"%@ → %@",v,remote]:remove?[NSString stringWithFormat:@"已安装 %@ · 源 %@",v,remote]:remote;
    NSString *preview=item[@"summaryPreview"];
    info.secondaryText=version.length&&preview.length?[NSString stringWithFormat:@"%@\n%@",version,preview]:version.length?version:preview;
    info.secondaryTextProperties.color=UIColor.secondaryLabelColor;
    info.secondaryTextProperties.numberOfLines=preview.length?(version.length?3:2):0;
    info.secondaryTextProperties.lineBreakMode=NSLineBreakByTruncatingTail;
    info.directionalLayoutMargins=NSDirectionalEdgeInsetsMake(17,64,17,6);
    cell.contentConfiguration=info;
    [cell bringSubviewToFront:cell.appIcon];
    [cell.appIcon loadIcon:item[@"icon"]];
    UIButton *btn=(id)cell.accessoryView;
    UIButtonConfiguration *style=update?[UIButtonConfiguration filledButtonConfiguration]:[UIButtonConfiguration tintedButtonConfiguration];
    style.baseBackgroundColor=remove?UIColor.systemRedColor:UIColor.systemBlueColor;
    if(remove)style.baseForegroundColor=UIColor.systemRedColor;
    style.cornerStyle=UIButtonConfigurationCornerStyleCapsule;
    style.buttonSize=UIButtonConfigurationSizeSmall;
    style.title=@{@"remove":@"卸载",@"update":@"更新",@"install":@"安装",@"blocked":@"受限",@"loading":@"检测中",@"unavailable":@"不可用"}[state];
    btn.configuration=style;
    btn.enabled=update||remove||[state isEqual:@"install"];
    btn.tag=path.row;
    [btn sizeToFit];
    return cell;
}
-(void)tableView:(UITableView *)table didSelectRowAtIndexPath:(NSIndexPath *)path {
    [table deselectRowAtIndexPath:path animated:YES];
    NSDictionary *r=self.items[path.row];
    UIViewController *details=[UIViewController new];
    details.title=r[@"name"];
    UITextView *text=[UITextView new];
    text.editable=NO;
    text.font=[UIFont preferredFontForTextStyle:UIFontTextStyleBody];
    text.textContainerInset=UIEdgeInsetsMake(20,16,20,16);
    text.text=[NSString stringWithFormat:@"%@\n%@\n\n%@\n\n版本记录\n\n%@",r[@"id"],[NSURL URLWithString:r[@"source"]].host,r[@"summary"],[r[@"history"] length]?r[@"history"]:@"暂无记录"];
    details.view=text;
    [self.navigationController pushViewController:details animated:YES];
}
@end

@interface LCUSourceGrid : UIView <UICollectionViewDataSource,UICollectionViewDelegateFlowLayout,UISearchBarDelegate>
@property(copy) NSArray *groups,*filtered;
@property(copy) void (^refresh)(NSString *);
@property(copy) void (^manage)(NSString *);
@property(copy) void (^performItem)(NSDictionary *);
@property(weak) UIViewController *host;
@property(weak) LCUSourceSheet *sheet;
@property(strong) UISearchBar *search;
@property(strong) UICollectionView *tiles;
@property(strong) UILabel *titleLabel,*emptyLabel;
@property(strong) UIButton *reloadButton,*addButton;
@property BOOL loading;
@end
@implementation LCUSourceGrid
-(instancetype)initWithFrame:(CGRect)frame {
    if((self=[super initWithFrame:frame])){
        self.backgroundColor=UIColor.systemBackgroundColor;
        _titleLabel=[UILabel new];
        _titleLabel.font=[UIFont boldSystemFontOfSize:32];
        _titleLabel.text=@"源";
        _reloadButton=[UIButton buttonWithType:UIButtonTypeSystem];
        _addButton=[UIButton buttonWithType:UIButtonTypeSystem];
        [_reloadButton setImage:[UIImage systemImageNamed:@"arrow.clockwise"] forState:UIControlStateNormal];
        [_addButton setImage:[UIImage systemImageNamed:@"plus"] forState:UIControlStateNormal];
        _reloadButton.accessibilityLabel=@"刷新所有源";
        _addButton.accessibilityLabel=@"前往原生页面添加源";
        [_reloadButton addTarget:self action:@selector(reloadAll) forControlEvents:UIControlEventTouchUpInside];
        [_addButton addTarget:self action:@selector(addSource) forControlEvents:UIControlEventTouchUpInside];
        for(UIButton *b in @[_reloadButton,_addButton]){
            b.backgroundColor=UIColor.secondarySystemBackgroundColor;
            b.tintColor=UIColor.labelColor;
            b.layer.cornerRadius=20;
        }
        _search=[UISearchBar new];
        _search.searchBarStyle=UISearchBarStyleMinimal;
        _search.placeholder=@"搜索源或应用";
        _search.delegate=self;
        UICollectionViewFlowLayout *layout=[UICollectionViewFlowLayout new];
        layout.minimumInteritemSpacing=10;
        layout.minimumLineSpacing=12;
        layout.sectionInset=UIEdgeInsetsMake(10,16,30,16);
        _tiles=[[UICollectionView alloc] initWithFrame:CGRectZero collectionViewLayout:layout];
        _tiles.delegate=self;
        _tiles.dataSource=self;
        _tiles.keyboardDismissMode=UIScrollViewKeyboardDismissModeOnDrag;
        _tiles.alwaysBounceVertical=YES;
        _tiles.backgroundColor=UIColor.clearColor;
        _tiles.contentInsetAdjustmentBehavior=UIScrollViewContentInsetAdjustmentNever;
        [_tiles registerClass:LCUTile.class forCellWithReuseIdentifier:@"tile"];
        _emptyLabel=[UILabel new];
        _emptyLabel.textColor=UIColor.secondaryLabelColor;
        _emptyLabel.textAlignment=NSTextAlignmentCenter;
        _emptyLabel.numberOfLines=0;
        for(UIView *v in @[_tiles,_titleLabel,_reloadButton,_addButton,_search,_emptyLabel])[self addSubview:v];
    }
    return self;
}
-(void)layoutSubviews {
    [super layoutSubviews];
    CGFloat w=self.bounds.size.width,y=self.safeAreaInsets.top+6;
    self.titleLabel.frame=CGRectMake(18,y,120,42);
    self.reloadButton.frame=CGRectMake(w-108,y,40,40);
    self.addButton.frame=CGRectMake(w-58,y,40,40);
    self.search.frame=CGRectMake(8,y+48,w-16,50);
    CGRect frame=CGRectMake(0,y+98,w,MAX(0,self.bounds.size.height-y-98));
    if(frame.size.width!=self.tiles.bounds.size.width)[self.tiles.collectionViewLayout invalidateLayout];
    self.tiles.frame=frame;
    self.emptyLabel.frame=CGRectInset(frame,16,0);
}
-(void)reloadAll {self.refresh(nil);}
-(void)addSource {self.manage(nil);}
-(void)searchBarSearchButtonClicked:(UISearchBar *)bar {[bar resignFirstResponder];}
-(void)searchBar:(UISearchBar *)bar textDidChange:(NSString *)text {[self applySearch];}
-(void)applySearch {
    NSString *q=self.search.text;
    NSMutableArray *result=[NSMutableArray new];
    for(NSDictionary *group in self.groups){
        if(!q.length||[group[@"name"] localizedCaseInsensitiveContainsString:q]){[result addObject:group];continue;}
        for(NSDictionary *app in group[@"items"]){
            if([app[@"name"] localizedCaseInsensitiveContainsString:q]||[app[@"id"] localizedCaseInsensitiveContainsString:q]){
                [result addObject:group];break;
            }
        }
    }
    self.filtered=result;
    self.reloadButton.enabled=!self.loading;
    self.emptyLabel.hidden=result.count>0;
    self.emptyLabel.text=self.loading?@"正在载入源…":q.length?@"没有匹配的源或应用":@"点右上角 ＋ 前往原生页面添加源";
    [self.tiles reloadData];
}
-(NSArray *)items:(NSDictionary *)group updates:(BOOL)only {
    if(!only)return group[@"items"];
    return [group[@"items"] filteredArrayUsingPredicate:[NSPredicate predicateWithFormat:@"action == %@",@"update"]];
}
-(void)displayGroups:(NSArray *)groups busy:(BOOL)busy {
    if([self.groups isEqual:groups]&&self.loading==busy)return;
    self.groups=groups;
    self.loading=busy;
    [self applySearch];
    if(self.sheet){
        NSArray *items=@[];
        for(NSDictionary *g in groups)if([g[@"source"] isEqual:self.sheet.sourceURL])items=[self items:g updates:self.sheet.updatesOnly];
        self.sheet.items=items;
        [self.sheet.tableView reloadData];
    }
}
-(NSInteger)collectionView:(UICollectionView *)view numberOfItemsInSection:(NSInteger)section {return self.filtered.count;}
-(CGSize)collectionView:(UICollectionView *)view layout:(UICollectionViewLayout *)layout sizeForItemAtIndexPath:(NSIndexPath *)path {
    CGFloat w=view.bounds.size.width;
    NSInteger columns=w<340?2:MAX(3,floor(w/145));
    CGFloat d=MAX(1,floor((w-32-10*(columns-1))/columns));
    return CGSizeMake(d,MAX(d,104));
}
-(UICollectionViewCell *)collectionView:(UICollectionView *)view cellForItemAtIndexPath:(NSIndexPath *)path {
    LCUTile *cell=[view dequeueReusableCellWithReuseIdentifier:@"tile" forIndexPath:path];
    NSDictionary *group=self.filtered[path.item];
    [cell.icon loadIcon:group[@"icon"]];
    cell.nameLabel.text=group[@"name"];
    cell.countLabel.text=group[@"error"]?:[NSString stringWithFormat:@"%lu 个应用",(unsigned long)[group[@"items"] count]];
    NSUInteger n=[self items:group updates:YES].count;
    cell.badge.hidden=!n;
    cell.badge.tag=path.item;
    [cell.badge setTitle:n>99?@"99+":[@(n) stringValue] forState:UIControlStateNormal];
    [cell.badge removeTarget:self action:@selector(badgeTap:) forControlEvents:UIControlEventTouchUpInside];
    [cell.badge addTarget:self action:@selector(badgeTap:) forControlEvents:UIControlEventTouchUpInside];
    return cell;
}
-(void)badgeTap:(UIButton *)button {[self show:button.tag updates:YES];}
-(void)collectionView:(UICollectionView *)view didSelectItemAtIndexPath:(NSIndexPath *)path {[self show:path.item updates:NO];}
-(void)show:(NSInteger)index updates:(BOOL)only {
    if(index<0||(NSUInteger)index>=self.filtered.count||self.host.presentedViewController)return;
    [self endEditing:YES];
    NSDictionary *group=self.filtered[index];
    if(group[@"error"]){if(!self.loading)self.refresh(group[@"source"]);return;}
    LCUSourceSheet *sheet=[[LCUSourceSheet alloc] initWithStyle:UITableViewStyleInsetGrouped];
    self.sheet=sheet;
    sheet.title=group[@"name"];
    __weak typeof(self) weakSelf=self;
    UIAction *copy=[UIAction actionWithTitle:@"复制源地址" image:[UIImage systemImageNamed:@"doc.on.doc"] identifier:nil handler:^(UIAction *a){
        UIPasteboard.generalPasteboard.string=group[@"source"];
    }];
    UIAction *refresh=[UIAction actionWithTitle:@"刷新此源" image:[UIImage systemImageNamed:@"arrow.clockwise"] identifier:nil handler:^(UIAction *a){
        LCUSourceGrid *grid=weakSelf;
        if(grid&&!grid.loading)grid.refresh(group[@"source"]);
    }];
    sheet.navigationItem.leftBarButtonItem=[[UIBarButtonItem alloc] initWithImage:[UIImage systemImageNamed:@"ellipsis.circle"] menu:[UIMenu menuWithTitle:@"" children:@[refresh,copy]]];
    sheet.sourceURL=group[@"source"];
    sheet.updatesOnly=only;
    sheet.items=[self items:group updates:only];
    sheet.performItem=self.performItem;
    UINavigationController *nav=[[UINavigationController alloc] initWithRootViewController:sheet];
    nav.modalPresentationStyle=UIModalPresentationPageSheet;
    nav.sheetPresentationController.detents=@[[UISheetPresentationControllerDetent mediumDetent],[UISheetPresentationControllerDetent largeDetent]];
    nav.sheetPresentationController.prefersGrabberVisible=YES;
    [self.host presentViewController:nav animated:YES completion:nil];
}
-(UIContextMenuConfiguration *)collectionView:(UICollectionView *)view contextMenuConfigurationForItemAtIndexPath:(NSIndexPath *)path point:(CGPoint)point {
    NSDictionary *group=self.filtered[path.item];
    NSString *url=group[@"source"];
    __weak typeof(self) weakSelf=self;
    return [UIContextMenuConfiguration configurationWithIdentifier:nil previewProvider:nil actionProvider:^UIMenu *(NSArray<UIMenuElement *> *suggestions){
        UIAction *reload=[UIAction actionWithTitle:@"刷新此源" image:[UIImage systemImageNamed:@"arrow.clockwise"] identifier:nil handler:^(UIAction *a){if(weakSelf)weakSelf.refresh(url);}];
        reload.attributes=weakSelf.loading?UIMenuElementAttributesDisabled:0;
        UIAction *copyURL=[UIAction actionWithTitle:@"复制源地址" image:[UIImage systemImageNamed:@"doc.on.doc"] identifier:nil handler:^(UIAction *a){UIPasteboard.generalPasteboard.string=url;}];
        UIAction *manage=[UIAction actionWithTitle:@"管理或删除源…" image:[UIImage systemImageNamed:@"ellipsis.circle"] identifier:nil handler:^(UIAction *a){if(weakSelf)weakSelf.manage(group[@"name"]);}];
        return [UIMenu menuWithTitle:group[@"name"] children:@[reload,copyURL,manage]];
    }];
}
@end
