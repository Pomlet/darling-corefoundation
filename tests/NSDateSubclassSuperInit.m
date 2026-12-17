#import <Foundation/Foundation.h>
#include <stdio.h>

static int failures;

static void check_result(const char *label, BOOL ok)
{
    printf("%s %s\n", ok ? "PASS" : "FAIL", label);
    failures += !ok;
}

// A subclass whose primitive initializer funnels into an initializer that calls [super init].
@interface ShiftedDate : NSDate
{
    NSTimeInterval _interval;
    BOOL _floating;
}
@property (readonly) NSUInteger initializations;
@end

@implementation ShiftedDate
{
    NSUInteger _initializations;
}

- (NSUInteger)initializations
{
    return _initializations;
}

- (id)initWithTimeIntervalSinceReferenceDate:(NSTimeInterval)interval
{
    return [self initWithTimeIntervalSinceReferenceDate:interval floating:NO];
}

- (id)initWithTimeIntervalSinceReferenceDate:(NSTimeInterval)interval floating:(BOOL)floating
{
    if (++_initializations > 3)
        return nil;
    self = [super init];
    if (self)
    {
        _interval = interval;
        _floating = floating;
    }
    return self;
}

- (NSTimeInterval)timeIntervalSinceReferenceDate
{
    return _interval;
}

@end

int main(void)
{
    @autoreleasepool
    {
        ShiftedDate *date = [[ShiftedDate alloc] initWithTimeIntervalSinceReferenceDate:1000];
        check_result("[super init] does not reenter the subclass initializer", date != nil && [date initializations] == 1);
        check_result("the subclass keeps its interval", [date timeIntervalSinceReferenceDate] == 1000);
        check_result("the subclass compares as a date", [date isEqualToDate:[NSDate dateWithTimeIntervalSinceReferenceDate:1000]]);

        NSTimeInterval now = [NSDate timeIntervalSinceReferenceDate];
        NSDate *plain = [[NSDate alloc] init];
        check_result("[[NSDate alloc] init] is the current date", fabs([plain timeIntervalSinceReferenceDate] - now) < 5);
        NSCalendarDate *calendarDate = [NSCalendarDate calendarDate];
        check_result("+[NSCalendarDate calendarDate] is the current date", fabs([calendarDate timeIntervalSinceReferenceDate] - now) < 5);
    }
    return failures != 0;
}
