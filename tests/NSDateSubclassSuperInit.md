# NSDate subclass [super init]

Build NSDateSubclassSuperInit.m against Foundation (MRC) and run it under Darling. A subclass of NSDate overrides `-initWithTimeIntervalSinceReferenceDate:` to call another initializer of its own that calls `[super init]`; `-init` and `-initWithTimeIntervalSinceReferenceDate:` are both designated initializers of NSDate, so `[super init]` must not come back to the subclass. The test also checks that `[[NSDate alloc] init]` and `+[NSCalendarDate calendarDate]` still give the current date.

Installed baseline: the first check fails (the subclass initializer is reentered); candidate: zero failures.
