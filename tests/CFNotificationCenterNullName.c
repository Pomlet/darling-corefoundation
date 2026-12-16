// Copyright (C) 2026 Lubos Dolezel
//
// An observer added with a NULL name receives every notification posted on
// the local center (from its object, when that is not NULL), and can be
// removed again.
// https://developer.apple.com/documentation/corefoundation/cfnotificationcenteraddobserver(_:_:_:_:_:_:)
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>

static int failures;
static int received;

static void expect(int ok, const char *what)
{
    printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok)
        failures++;
}

static void callback(CFNotificationCenterRef center, void *observer, CFStringRef name, const void *object, CFDictionaryRef userInfo)
{
    received++;
}

int main(void)
{
    CFNotificationCenterRef center = CFNotificationCenterGetLocalCenter();
    static int observer, object, other;

    CFNotificationCenterAddObserver(center, &observer, callback, NULL, NULL, CFNotificationSuspensionBehaviorDeliverImmediately);
    CFNotificationCenterPostNotification(center, CFSTR("First"), NULL, NULL, true);
    CFNotificationCenterPostNotification(center, CFSTR("Second"), &object, NULL, true);
    expect(received == 2, "a NULL name observes every notification");

    CFNotificationCenterRemoveObserver(center, &observer, CFSTR("First"), NULL);
    CFNotificationCenterPostNotification(center, CFSTR("Third"), NULL, NULL, true);
    expect(received == 3, "removing a named registration keeps the NULL-name one");

    CFNotificationCenterRemoveObserver(center, &observer, NULL, NULL);
    CFNotificationCenterPostNotification(center, CFSTR("Fourth"), NULL, NULL, true);
    expect(received == 3, "removing with a NULL name removes it");

    received = 0;
    CFNotificationCenterAddObserver(center, &observer, callback, NULL, &object, CFNotificationSuspensionBehaviorDeliverImmediately);
    CFNotificationCenterPostNotification(center, CFSTR("Fifth"), &other, NULL, true);
    CFNotificationCenterPostNotification(center, CFSTR("Sixth"), &object, NULL, true);
    expect(received == 1, "a NULL name with an object observes that object's notifications");
    CFNotificationCenterRemoveObserver(center, &observer, NULL, &object);

    return failures != 0;
}
