#pragma once
#import <UIKit/UIKit.h>

// Main-thread integration points for the embedded grid. No external dylib required.
UIView *LCUGridUpdateRow(UIViewController *grid);
void LCUAddGridUpdateAction(UIAlertController *sheet, NSString *entryKey);
