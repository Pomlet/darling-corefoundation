# CFNotificationCenter observers with a NULL name

Build CFNotificationCenterNullName.c against CoreFoundation and run it under Darling.

Checks:
1. An observer added with a NULL name is called for every notification.
2. Removing the same observer with a specific name keeps its NULL-name registration.
3. Removing it with a NULL name removes it.
4. A NULL name together with an object observes only that object's notifications.

Before the change adding the observer crashed copying the NULL name.
