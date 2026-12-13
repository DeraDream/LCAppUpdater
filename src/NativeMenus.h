#pragma once
#import <UIKit/UIKit.h>

// Ask the matched host row for actions, without presenting its context menu.
UIMenu *LCUHostActions(UIView *host, UIView *exclude, NSString *identity, BOOL app, NSArray<UIMenuElement *> *suggestions);
