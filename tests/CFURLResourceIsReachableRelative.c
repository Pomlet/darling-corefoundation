// Copyright (C) 2026 Lubos Dolezel
//
// CFURLResourceIsReachable checks the resource a relative URL resolves to
// against its base, whatever the working directory is, also after path
// components are appended to the relative URL.
// https://developer.apple.com/documentation/corefoundation/cfurlresourceisreachable(_:_:)
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int failures;

static void expect(int ok, const char *what)
{
    printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok)
        failures++;
}

static CFURLRef relativeURL(const char *path, Boolean isDirectory, CFURLRef base)
{
    return CFURLCreateFromFileSystemRepresentationRelativeToBase(NULL, (const UInt8 *)path, strlen(path), isDirectory, base);
}

int main(void)
{
    char dir[] = "/tmp/cfurl-reachable-XXXXXX";
    if (mkdtemp(dir) == NULL)
        return 2;

    char path[1100];
    snprintf(path, sizeof path, "%s/Contents", dir);
    mkdir(path, 0755);
    snprintf(path, sizeof path, "%s/Contents/file", dir);
    FILE *f = fopen(path, "w");
    if (f == NULL)
        return 2;
    fclose(f);

    // Nothing named Contents exists in the working directory.
    chdir("/");

    CFURLRef base = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)dir, strlen(dir), true);
    CFURLRef file = relativeURL("Contents/file", false, base);
    expect(CFURLResourceIsReachable(file, NULL), "a relative URL to an existing file is reachable");

    CFURLRef contents = relativeURL("Contents/", true, base);
    CFURLRef appended = CFURLCreateCopyAppendingPathComponent(NULL, contents, CFSTR("file"), false);
    expect(CFURLResourceIsReachable(appended, NULL), "a component appended to a relative directory URL is reachable");

    CFURLRef missing = relativeURL("Contents/missing", false, base);
    CFErrorRef error = NULL;
    expect(!CFURLResourceIsReachable(missing, &error) && error != NULL, "a missing relative resource is not reachable and reports an error");
    if (error != NULL)
        CFRelease(error);

    CFRelease(missing);
    CFRelease(appended);
    CFRelease(contents);
    CFRelease(file);
    CFRelease(base);

    unlink(path);
    snprintf(path, sizeof path, "%s/Contents", dir);
    rmdir(path);
    rmdir(dir);

    printf(failures ? "FAIL (%d)\n" : "PASS\n", failures);
    return failures != 0;
}
