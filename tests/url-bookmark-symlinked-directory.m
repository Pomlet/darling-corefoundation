// url-bookmark-symlinked-directory: bookmark data of a file reached through a symbolic link to a directory (as
// /tmp is to /private/tmp) resolves, through NSURL and through CFURL, to that same file: not stale, the same
// name, a file URL without a trailing slash, and the path either as made or with the link resolved. The name and
// path kept in the data (resourceValuesForKeys:fromBookmarkData:) are those of the file. Checks the same through
// /tmp itself. Prints "FAIL: ..." for each check that does not hold and exits 1 if any did; prints PASS otherwise.
// Link with -framework Foundation.
#import <Foundation/Foundation.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

static int failures;

static void expect(BOOL ok, NSString *what)
{
    if (!ok)
    {
        printf("FAIL: %s\n", [what UTF8String]);
        failures++;
    }
}

static BOOL sameFile(NSString *a, NSString *b)
{
    struct stat sa, sb;
    return stat(a.fileSystemRepresentation, &sa) == 0 && stat(b.fileSystemRepresentation, &sb) == 0
        && sa.st_dev == sb.st_dev && sa.st_ino == sb.st_ino;
}

// The path a bookmark of LINKED resolves to may be LINKED or REAL, the same file without the link.
static void roundTrip(NSString *linked, NSString *real, NSURLBookmarkCreationOptions options)
{
    NSString *label = [NSString stringWithFormat:@"%@ (options 0x%lx)", linked, (unsigned long)options];
    NSURL *url = [NSURL fileURLWithPath:linked isDirectory:NO];
    NSError *error = nil;
    NSData *bookmark = [url bookmarkDataWithOptions:options includingResourceValuesForKeys:nil relativeToURL:nil error:&error];
    expect(bookmark != nil, [NSString stringWithFormat:@"%@: no bookmark data: %@", label, error]);
    if (bookmark == nil)
        return;

    BOOL stale = YES;
    NSURL *resolved = [NSURL URLByResolvingBookmarkData:bookmark options:0 relativeToURL:nil bookmarkDataIsStale:&stale error:&error];
    expect(resolved != nil, [NSString stringWithFormat:@"%@: does not resolve: %@", label, error]);
    expect(!stale, [NSString stringWithFormat:@"%@: resolves as stale", label]);
    expect(resolved.isFileURL && !resolved.hasDirectoryPath, [NSString stringWithFormat:@"%@: resolves to %@, not a file URL of a file", label, resolved]);
    expect([resolved.lastPathComponent isEqual:linked.lastPathComponent], [NSString stringWithFormat:@"%@: resolves to the name %@", label, resolved.lastPathComponent]);
    expect([resolved.path isEqual:linked] || [resolved.path isEqual:real], [NSString stringWithFormat:@"%@: resolves to %@", label, resolved.path]);
    expect(resolved.path != nil && sameFile(resolved.path, real), [NSString stringWithFormat:@"%@: resolves to another item: %@", label, resolved.path]);
    expect([resolved checkResourceIsReachableAndReturnError:NULL], [NSString stringWithFormat:@"%@: resolved URL %@ is not reachable", label, resolved]);

    NSDictionary *values = [NSURL resourceValuesForKeys:@[NSURLNameKey, NSURLPathKey] fromBookmarkData:bookmark];
    expect([values[NSURLNameKey] isEqual:linked.lastPathComponent], [NSString stringWithFormat:@"%@: bookmark name %@", label, values[NSURLNameKey]]);
    NSString *keptPath = values[NSURLPathKey];
    // The kept path has its links resolved, as observed on macOS 27.2.1.
    char resolvedReal[PATH_MAX];
    NSString *fullyResolved = realpath(real.fileSystemRepresentation, resolvedReal) ? [NSString stringWithUTF8String:resolvedReal] : real;
    expect([keptPath isEqual:fullyResolved], [NSString stringWithFormat:@"%@: bookmark path %@, expected %@", label, keptPath, fullyResolved]);

    Boolean cfStale = true;
    CFErrorRef cfError = NULL;
    CFURLRef cf = CFURLCreateByResolvingBookmarkData(NULL, (CFDataRef)bookmark, 0, NULL, NULL, &cfStale, &cfError);
    expect(cf != NULL && !cfStale && !CFURLHasDirectoryPath(cf), [NSString stringWithFormat:@"CFURL: %@ resolves to %@ (stale %d, error %@)", label, cf, cfStale, cfError]);
    if (cf)
    {
        NSString *cfPath = [(NSURL *)cf path];
        expect([cfPath isEqual:linked] || [cfPath isEqual:real], [NSString stringWithFormat:@"CFURL: %@ resolves to %@", label, cfPath]);
        CFRelease(cf);
    }
    if (cfError)
        CFRelease(cfError);
}

static void roundTrips(NSString *linked, NSString *real)
{
    roundTrip(linked, real, 0);
    // On macOS this needs ScopedBookmarksAgent, which a login session provides (an SSH session gets error 256).
    roundTrip(linked, real, NSURLBookmarkCreationWithSecurityScope);
    roundTrip(linked, real, NSURLBookmarkCreationSuitableForBookmarkFile);
}

int main(void)
{
    @autoreleasepool
    {
        NSFileManager *manager = [NSFileManager defaultManager];
        char template[] = "/tmp/url-bookmark-symlinked-directory.XXXXXX";
        char real[PATH_MAX];
        if (mkdtemp(template) == NULL || realpath(template, real) == NULL)
            return 2;
        NSString *viaTmp = [NSString stringWithUTF8String:template];
        NSString *dir = [NSString stringWithUTF8String:real];

        NSString *target = [dir stringByAppendingPathComponent:@"target"];
        NSString *docs = [target stringByAppendingPathComponent:@"docs"];
        NSString *file = [docs stringByAppendingPathComponent:@"sample.docx"];
        NSString *link = [dir stringByAppendingPathComponent:@"link"];
        if (![manager createDirectoryAtPath:docs withIntermediateDirectories:YES attributes:nil error:NULL]
            || ![@"sample" writeToFile:file atomically:NO encoding:NSUTF8StringEncoding error:NULL]
            || symlink("target", link.fileSystemRepresentation) != 0)
            return 2;

        // A link made for the test, below a directory without links.
        roundTrips([link stringByAppendingPathComponent:@"docs/sample.docx"], file);

        // /tmp, a link to /private/tmp on macOS, when the temporary directory was made through one.
        if (![viaTmp isEqual:dir])
            roundTrips([viaTmp stringByAppendingPathComponent:@"target/docs/sample.docx"], file);

        [manager removeItemAtPath:dir error:NULL];
    }
    if (failures)
        return 1;
    printf("PASS\n");
    return 0;
}
