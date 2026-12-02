// Every volume capability key is a boolean, never nil. Office reads
// NSURLVolumeSupportsAdvisoryFileLockingKey with CFBooleanGetValue and crashed on the nil value.
// Evidence: Word's startup crash (mso20 passes the value straight to CFBooleanGetValue).
#import <Foundation/Foundation.h>
#include <assert.h>
#include <stdio.h>

int main(int argc, char **argv)
{
    @autoreleasepool
    {
        NSArray *keys = @[
            NSURLVolumeSupportsPersistentIDsKey, NSURLVolumeSupportsSymbolicLinksKey,
            NSURLVolumeSupportsHardLinksKey, NSURLVolumeSupportsJournalingKey, NSURLVolumeIsJournalingKey,
            NSURLVolumeSupportsSparseFilesKey, NSURLVolumeSupportsZeroRunsKey,
            NSURLVolumeSupportsCaseSensitiveNamesKey, NSURLVolumeSupportsCasePreservedNamesKey,
            NSURLVolumeSupportsRootDirectoryDatesKey, NSURLVolumeSupportsVolumeSizesKey,
            NSURLVolumeSupportsRenamingKey, NSURLVolumeSupportsAdvisoryFileLockingKey,
            NSURLVolumeSupportsExtendedSecurityKey,
        ];

        for (NSString *path in @[@"/", NSTemporaryDirectory()])
        {
            NSURL *url = [NSURL fileURLWithPath:path];
            for (NSString *key in keys)
            {
                id value = nil;
                [url removeAllCachedResourceValues];
                assert([url getResourceValue:&value forKey:key error:NULL]);
                assert([value isKindOfClass:[NSNumber class]]);

                CFBooleanRef boolean = NULL;
                assert(CFURLCopyResourcePropertyForKey((CFURLRef)url, (CFStringRef)key, &boolean, NULL));
                assert(boolean != NULL);
                CFRelease(boolean);
            }
        }

        NSURL *root = [NSURL fileURLWithPath:@"/"];
        NSNumber *locking = nil;
        [root getResourceValue:&locking forKey:NSURLVolumeSupportsAdvisoryFileLockingKey error:NULL];
        assert([locking boolValue]);

        // A path that doesn't exist is an error with no value, which callers check before reading the value.
        NSURL *missing = [NSURL fileURLWithPath:@"/nonexistent-pomlet-volume-test/file.db"];
        CFBooleanRef absent = NULL;
        CFErrorRef error = NULL;
        assert(!CFURLCopyResourcePropertyForKey((CFURLRef)missing,
            (CFStringRef)NSURLVolumeSupportsAdvisoryFileLockingKey, &absent, &error));
        assert(absent == NULL && error != NULL);
        CFRelease(error);
    }
    printf("volume capability keys: passed\n");
    return 0;
}
