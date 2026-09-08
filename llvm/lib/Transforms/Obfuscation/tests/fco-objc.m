#import <Foundation/Foundation.h>
#import <objc/runtime.h>

__attribute__((objc_runtime_name("FCOActualName")))
@interface FCOSourceName : NSObject
- (NSInteger)value;
@end
@implementation FCOSourceName
- (NSInteger)value { return 42; }
@end

__attribute__((noinline, annotate("nofco")))
static SEL excludedSelector(void) { return @selector(value); }

__attribute__((noinline))
static SEL selectedSelector(void) { return @selector(value); }

int main(void) {
  @autoreleasepool {
    FCOSourceName *object = [[FCOSourceName alloc] init];
    if ([object value] != 42 ||
        selectedSelector() != excludedSelector() ||
        selectedSelector() != sel_registerName("value") ||
        ![object respondsToSelector:selectedSelector()] ||
        [FCOSourceName class] != objc_getClass("FCOActualName"))
      return 1;
    puts("objc-fco-ok");
  }
  return 0;
}
