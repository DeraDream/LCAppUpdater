#import <UIKit/UIKit.h>

// Lives in the host view, below native confirmation sheets. Does not present a
// controller, so LC can present its own replacement prompt while we observe it.
@interface LCUTransferCard : UIView
@property(strong) LCUSourceIcon *icon;
@property(strong) UILabel *nameLabel,*versionLabel,*stateLabel,*percent,*sizeLabel,*speedLabel;
@property(strong) UIProgressView *bar;
@property(strong) UIActivityIndicatorView *spinner;
@property(strong) UIButton *action;
@property NSTimeInterval lastSample;
@property int64_t lastBytes;
@property double speed;
@end

@implementation LCUTransferCard
-(UILabel *)label:(CGFloat)size bold:(BOOL)bold {
    UILabel *label=[UILabel new];
    label.font=[UIFont systemFontOfSize:size weight:bold?UIFontWeightSemibold:UIFontWeightRegular];
    label.textColor=bold?UIColor.labelColor:UIColor.secondaryLabelColor;
    label.adjustsFontSizeToFitWidth=YES;
    label.minimumScaleFactor=0.75;
    return label;
}
-(UIStackView *)pair:(UIView *)left right:(UIView *)right {
    UIStackView *pair=[[UIStackView alloc] initWithArrangedSubviews:@[left,right]];
    pair.spacing=8;
    pair.alignment=UIStackViewAlignmentCenter;
    [right setContentHuggingPriority:UILayoutPriorityRequired forAxis:UILayoutConstraintAxisHorizontal];
    [left setContentCompressionResistancePriority:UILayoutPriorityDefaultLow forAxis:UILayoutConstraintAxisHorizontal];
    return pair;
}
-(instancetype)initWithFrame:(CGRect)frame {
    if((self=[super initWithFrame:frame])){
        self.autoresizingMask=UIViewAutoresizingFlexibleWidth|UIViewAutoresizingFlexibleHeight;
        self.accessibilityViewIsModal=YES;
        UIVisualEffectView *veil=[[UIVisualEffectView alloc] initWithEffect:[UIBlurEffect effectWithStyle:UIBlurEffectStyleSystemUltraThinMaterialDark]];
        veil.frame=self.bounds;
        veil.autoresizingMask=self.autoresizingMask;
        veil.alpha=0.68;
        [self addSubview:veil];
        self.backgroundColor=[UIColor.blackColor colorWithAlphaComponent:0.25];
        UIVisualEffectView *card=[[UIVisualEffectView alloc] initWithEffect:[UIBlurEffect effectWithStyle:UIBlurEffectStyleSystemThickMaterial]];
        card.translatesAutoresizingMaskIntoConstraints=NO;
        card.layer.cornerRadius=26;
        card.layer.cornerCurve=kCACornerCurveContinuous;
        card.clipsToBounds=YES;
        card.layer.borderWidth=0.5;
        card.layer.borderColor=[UIColor colorWithWhite:1 alpha:0.22].CGColor;
        [self addSubview:card];
        _icon=[LCUSourceIcon new];
        _nameLabel=[self label:20 bold:YES];
        _versionLabel=[self label:14 bold:NO];
        UIStackView *titles=[[UIStackView alloc] initWithArrangedSubviews:@[_nameLabel,_versionLabel]];
        titles.axis=UILayoutConstraintAxisVertical;
        titles.spacing=4;
        UIStackView *header=[[UIStackView alloc] initWithArrangedSubviews:@[_icon,titles]];
        header.spacing=13;
        header.alignment=UIStackViewAlignmentCenter;
        _stateLabel=[self label:16 bold:YES];
        _percent=[self label:17 bold:YES];
        _percent.font=[UIFont monospacedDigitSystemFontOfSize:17 weight:UIFontWeightSemibold];
        _percent.textColor=UIColor.systemBlueColor;
        _spinner=[[UIActivityIndicatorView alloc] initWithActivityIndicatorStyle:UIActivityIndicatorViewStyleMedium];
        UIStackView *status=[self pair:_stateLabel right:_percent];
        [status addArrangedSubview:_spinner];
        _bar=[[UIProgressView alloc] initWithProgressViewStyle:UIProgressViewStyleDefault];
        _bar.progressTintColor=UIColor.systemBlueColor;
        _bar.layer.cornerRadius=3;
        _bar.clipsToBounds=YES;
        _sizeLabel=[self label:13 bold:NO];
        _speedLabel=[self label:13 bold:NO];
        _action=[UIButton buttonWithType:UIButtonTypeSystem];
        _action.backgroundColor=UIColor.tertiarySystemFillColor;
        _action.layer.cornerRadius=15;
        _action.titleLabel.font=[UIFont systemFontOfSize:16 weight:UIFontWeightSemibold];
        UIStackView *details=[self pair:_sizeLabel right:_speedLabel];
        UIStackView *stack=[[UIStackView alloc] initWithArrangedSubviews:@[header,status,_bar,details,_action]];
        stack.axis=UILayoutConstraintAxisVertical;
        stack.spacing=10;
        [stack setCustomSpacing:19 afterView:header];
        [stack setCustomSpacing:19 afterView:details];
        stack.translatesAutoresizingMaskIntoConstraints=NO;
        [card.contentView addSubview:stack];
        NSLayoutConstraint *width=[card.widthAnchor constraintEqualToAnchor:self.safeAreaLayoutGuide.widthAnchor multiplier:0.86];
        width.priority=UILayoutPriorityDefaultHigh;
        [NSLayoutConstraint activateConstraints:@[
            [card.centerXAnchor constraintEqualToAnchor:self.safeAreaLayoutGuide.centerXAnchor],
            [card.centerYAnchor constraintEqualToAnchor:self.safeAreaLayoutGuide.centerYAnchor],
            width,[card.widthAnchor constraintLessThanOrEqualToConstant:370],
            [stack.leadingAnchor constraintEqualToAnchor:card.contentView.leadingAnchor constant:20],
            [stack.trailingAnchor constraintEqualToAnchor:card.contentView.trailingAnchor constant:-20],
            [stack.topAnchor constraintEqualToAnchor:card.contentView.topAnchor constant:20],
            [stack.bottomAnchor constraintEqualToAnchor:card.contentView.bottomAnchor constant:-20],
            [_icon.widthAnchor constraintEqualToConstant:52],[_icon.heightAnchor constraintEqualToConstant:52],
            [_bar.heightAnchor constraintEqualToConstant:6],[_action.heightAnchor constraintEqualToConstant:46]
        ]];
    }
    return self;
}
-(void)showTask:(NSURLSessionDownloadTask *)task now:(NSTimeInterval)now number:(NSUInteger)number total:(NSUInteger)total {
    int64_t n=MAX(0,task.countOfBytesReceived),length=task.countOfBytesExpectedToReceive;
    double elapsed=now-self.lastSample;
    if(elapsed>=0.4){
        double sample=MAX(0,n-self.lastBytes)/elapsed;
        self.speed=self.speed?self.speed*0.45+sample*0.55:sample;
        self.lastSample=now;
        self.lastBytes=n;
    }
    self.stateLabel.text=total>1?[NSString stringWithFormat:@"正在下载 · %lu/%lu",(unsigned long)number,(unsigned long)total]:@"正在下载";
    self.action.tintColor=UIColor.systemRedColor;
    [self.action setTitle:@"取消下载" forState:UIControlStateNormal];
    NSString *received=[NSByteCountFormatter stringFromByteCount:n countStyle:NSByteCountFormatterCountStyleFile];
    self.speedLabel.text=self.speed>0?[NSString stringWithFormat:@"%@/s",[NSByteCountFormatter stringFromByteCount:(int64_t)self.speed countStyle:NSByteCountFormatterCountStyleFile]]:@"—";
    self.bar.hidden=length<=0;
    if(length>0){
        [self.spinner stopAnimating];
        float fraction=MIN(1,(double)n/length);
        self.percent.text=[NSString stringWithFormat:@"%d%%",(int)floor(fraction*100)];
        [self.bar setProgress:fraction animated:YES];
        self.sizeLabel.text=[NSString stringWithFormat:@"%@ / %@",received,[NSByteCountFormatter stringFromByteCount:length countStyle:NSByteCountFormatterCountStyleFile]];
    }else{
        [self.spinner startAnimating];
        self.percent.text=nil;
        self.sizeLabel.text=received;
    }
}
-(void)status:(NSString *)status detail:(NSString *)detail button:(NSString *)button {
    self.stateLabel.text=status;
    self.percent.text=nil;
    self.bar.hidden=YES;
    self.speedLabel.text=nil;
    self.sizeLabel.text=detail;
    self.sizeLabel.numberOfLines=2;
    if(button)[self.spinner startAnimating];else [self.spinner stopAnimating];
    self.action.hidden=!button;
    self.action.tintColor=UIColor.systemBlueColor;
    [self.action setTitle:button forState:UIControlStateNormal];
}
@end
