#import "NativeMenus.h"
#import <objc/runtime.h>

// Look only at materialized host rows. Never instantiate an offscreen SwiftUI row
// or infer an action's target from display order, the grid icon name or coordinates.
static BOOL LCUMatchesMenuText(NSString *text, NSString *wanted, BOOL bundle){
    if(!wanted.length||!text.length)return NO;
    return bundle?[text.lowercaseString hasSuffix:[@" - " stringByAppendingString:wanted.lowercaseString]]:[text isEqual:wanted];
}
static BOOL LCUContainsMenuText(UIView *v,NSString *wanted,BOOL bundle){
    if(LCUMatchesMenuText(v.accessibilityLabel,wanted,bundle))return YES;
    if([v isKindOfClass:UILabel.class]&&LCUMatchesMenuText(((UILabel *)v).text,wanted,bundle))return YES;
    // SwiftUI hosting views may vend virtual accessibility elements rather than UILabels.
    NSInteger count=[v accessibilityElementCount];
    if(count>0&&count<=64)for(NSInteger i=0;i<count;i++){
        id el=[v accessibilityElementAtIndex:i];
        if([el respondsToSelector:@selector(accessibilityLabel)]&&LCUMatchesMenuText([el accessibilityLabel],wanted,bundle))return YES;
    }
    for(UIView *child in v.subviews)if(LCUContainsMenuText(child,wanted,bundle))return YES;
    return NO;
}
static void LCUCollectMenuRows(UIView *v,UIView *exclude,NSString *wanted,BOOL app,NSMutableArray *out){
    if(v==exclude||!v.window||v.hidden||v.alpha<0.01)return;
    if(app){
        for(id<UIInteraction> item in v.interactions){
            if(![item isKindOfClass:UIContextMenuInteraction.class])continue;
            UIContextMenuInteraction *i=(id)item;
            if([NSStringFromClass([(id)i.delegate class]) containsString:@"UIKitContextMenuContainer"]&&LCUContainsMenuText(v,wanted,YES))[out addObject:i];
        }
    }else if([v isKindOfClass:UITableViewCell.class]||[v isKindOfClass:UICollectionViewCell.class]){
        if(LCUContainsMenuText(v,wanted,NO))[out addObject:v];
        return;
    }
    for(UIView *child in v.subviews)LCUCollectMenuRows(child,exclude,wanted,app,out);
}
static UIContextMenuConfiguration *LCUInteractionMenu(UIContextMenuInteraction *i){
    UIView *v=i.view;
    CGPoint center=CGPointMake(CGRectGetMidX(v.bounds),CGRectGetMidY(v.bounds));
    return [i.delegate contextMenuInteraction:i configurationForMenuAtLocation:center];
}
static void LCUCellMenuInteractions(UIView *v,NSMutableArray *found){
    if(v.hidden||v.alpha<0.01||[v isKindOfClass:UIControl.class])return;
    for(id<UIInteraction> i in v.interactions)if([i isKindOfClass:UIContextMenuInteraction.class])[found addObject:i];
    for(UIView *child in v.subviews)LCUCellMenuInteractions(child,found);
}
static UIContextMenuConfiguration *LCUHostMenu(UIView *host,UIView *exclude,NSString *wanted,BOOL app){
    if(!host||!wanted.length)return nil;
    NSMutableArray *rows=[NSMutableArray new];
    LCUCollectMenuRows(host,exclude,wanted,app,rows);
    if(rows.count!=1)return nil;
    if(app)return LCUInteractionMenu(rows.firstObject);
    UIView *cell=rows.firstObject;
    NSMutableArray *direct=[NSMutableArray new];
    LCUCellMenuInteractions(cell,direct);
    if(direct.count==1){UIContextMenuConfiguration *c=LCUInteractionMenu(direct.firstObject);if(c)return c;}
    CGPoint center=CGPointMake(CGRectGetMidX(cell.bounds),CGRectGetMidY(cell.bounds));
    for(UIView *parent=cell.superview;parent;parent=parent.superview){
        CGPoint p=[cell convertPoint:center toView:parent];
        if([parent isKindOfClass:UITableView.class]&&[cell isKindOfClass:UITableViewCell.class]){
            UITableView *table=(id)parent;
            NSIndexPath *path=[table indexPathForCell:(id)cell];
            if(path&&[table.delegate respondsToSelector:@selector(tableView:contextMenuConfigurationForRowAtIndexPath:point:)])return [table.delegate tableView:table contextMenuConfigurationForRowAtIndexPath:path point:p];
            break;
        }
        if([parent isKindOfClass:UICollectionView.class]&&[cell isKindOfClass:UICollectionViewCell.class]){
            UICollectionView *collection=(id)parent;
            NSIndexPath *path=[collection indexPathForCell:(id)cell];
            if(!path)return nil;
            if(@available(iOS 16.0,*))if([collection.delegate respondsToSelector:@selector(collectionView:contextMenuConfigurationForItemsAtIndexPaths:point:)])return [collection.delegate collectionView:collection contextMenuConfigurationForItemsAtIndexPaths:@[path] point:p];
            if([collection.delegate respondsToSelector:@selector(collectionView:contextMenuConfigurationForItemAtIndexPath:point:)])return [collection.delegate collectionView:collection contextMenuConfigurationForItemAtIndexPath:path point:p];
            break;
        }
    }
    return nil;
}
// UIKit exposes the configuration factory, but not a getter for its actionProvider.
// Capture only configurations produced synchronously by our main-thread row query.
// Other menus pass through unchanged; no private KVC or simulated long press.
static _Thread_local BOOL capturing;
static char providerKey;
typedef UIContextMenuConfiguration *(*Factory)(id,SEL,id,UIContextMenuContentPreviewProvider,UIContextMenuActionProvider);
static Factory originalFactory;
static UIContextMenuConfiguration *captureFactory(id cls,SEL sel,id ident,UIContextMenuContentPreviewProvider preview,UIContextMenuActionProvider provider){
    UIContextMenuConfiguration *config=originalFactory(cls,sel,ident,preview,provider);
    if(capturing&&provider&&config)objc_setAssociatedObject(config,&providerKey,provider,OBJC_ASSOCIATION_COPY_NONATOMIC);
    return config;
}
UIMenu *LCUHostActions(UIView *host,UIView *exclude,NSString *identity,BOOL app,NSArray<UIMenuElement *> *suggestions){
    if(!host.window||!NSThread.isMainThread||capturing)return nil;
    static dispatch_once_t once;
    dispatch_once(&once,^{
        SEL sel=@selector(configurationWithIdentifier:previewProvider:actionProvider:);
        Method m=class_getClassMethod(UIContextMenuConfiguration.class,sel);
        if(m){originalFactory=(Factory)method_getImplementation(m);method_setImplementation(m,(IMP)captureFactory);}
    });
    if(!originalFactory)return nil;
    UIContextMenuConfiguration *config=nil;
    capturing=YES;
    @try {config=LCUHostMenu(host,exclude,identity,app);}
    @finally {capturing=NO;}
    if(!config)return nil;
    UIContextMenuActionProvider provider=objc_getAssociatedObject(config,&providerKey);
    objc_setAssociatedObject(config,&providerKey,nil,OBJC_ASSOCIATION_ASSIGN);
    return provider?provider(suggestions?:@[]):nil;
}
