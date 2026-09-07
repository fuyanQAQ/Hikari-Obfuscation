#import <Foundation/Foundation.h>

@interface NPMSmokeObject : NSObject
- (instancetype)initWithValue:(NSInteger)value;
- (NSInteger)value;
@end

@implementation NPMSmokeObject {
  NSInteger _value;
}
- (instancetype)initWithValue:(NSInteger)value {
  self = [super init];
  if (self)
    _value = value;
  return self;
}
- (NSInteger)value { return _value; }
@end

int main(void) {
  @autoreleasepool {
    NPMSmokeObject *object = [[NPMSmokeObject alloc] initWithValue:42];
    printf("%ld\n", (long)[object value]);
  }
}
