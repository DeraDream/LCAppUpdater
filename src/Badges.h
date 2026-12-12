@protocol LCUGridItem
-(NSString *)representedEntryKey;
-(UIImageView *)icon;
-(UIButton *)closeBadge;
@end

// Native LCAppBannerRootView renders the bundle ID in its version label.
static BOOL matchesLabel(UIView *v,NSSet *ids){
    if([v isKindOfClass:UILabel.class]){
        NSArray *parts=[((UILabel *)v).text componentsSeparatedByString:@" - "];
        if(parts.count==2 && [ids containsObject:[parts.lastObject lowercaseString]])return YES;
    }
    for(UIView *child in v.subviews)if(matchesLabel(child,ids))return YES;
    return NO;
}

static void placeBadge(UIImageView *icon,BOOL left,NSMutableArray *badges){
    UIView *parent=icon.superview;
    if(!parent||icon.hidden||icon.alpha<0.01||CGRectGetWidth(icon.frame)<28)return;
    UIImageView *dot=[[UIImageView alloc] initWithImage:[UIImage systemImageNamed:@"arrow.up" withConfiguration:[UIImageSymbolConfiguration configurationWithPointSize:11 weight:UIImageSymbolWeightBold]]];
    dot.contentMode=UIViewContentModeCenter;
    dot.userInteractionEnabled=NO;
    dot.isAccessibilityElement=NO;
    dot.backgroundColor=UIColor.systemBlueColor;
    dot.tintColor=UIColor.whiteColor;
    dot.layer.cornerRadius=10;
    dot.layer.borderWidth=1.5;
    dot.layer.borderColor=UIColor.whiteColor.CGColor;
    dot.bounds=CGRectMake(0,0,20,20);
    dot.center=CGPointMake(left?CGRectGetMinX(icon.frame)+7:CGRectGetMaxX(icon.frame)-7,CGRectGetMinY(icon.frame)+7);
    [parent addSubview:dot];
    [badges addObject:dot];
}

static void markApps(UIView *view,NSSet *ids,NSSet *keys,NSMutableArray *badges){
    if(view.hidden||view.alpha<0.01)return;
    if([view isKindOfClass:NSClassFromString(@"LGCell")]&&[view respondsToSelector:@selector(representedEntryKey)]&&[view respondsToSelector:@selector(icon)]){
        id<LCUGridItem> cell=(id)view;
        if(cell.representedEntryKey&&[keys containsObject:cell.representedEntryKey]){
            UIButton *close=[view respondsToSelector:@selector(closeBadge)]?cell.closeBadge:nil;
            placeBadge(cell.icon,close&&!close.hidden&&close.alpha>0.01,badges);
        }
        return;
    }
    if([NSStringFromClass(view.class) hasSuffix:@"LCAppBannerRootView"]){
        if(matchesLabel(view,ids)){
            for(UIView *child in view.subviews){
                if([child isKindOfClass:UIImageView.class]&&fabs(child.bounds.size.width-60)<1&&fabs(child.bounds.size.height-60)<1){
                    placeBadge((UIImageView *)child,NO,badges);
                    break;
                }
            }
        }
        return;
    }
    for(UIView *child in view.subviews)markApps(child,ids,keys,badges);
}
