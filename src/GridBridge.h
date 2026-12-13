#pragma once
#import <UIKit/UIKit.h>

// Main-thread integration points for the embedded grid. No external dylib required.
void LCUGridAppsChanged(void);
UIView *LCUGridUpdateRow(UIViewController *grid);
void LCUAddGridUpdateAction(UIAlertController *sheet, NSString *entryKey);
