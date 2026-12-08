# CFURLResourceIsReachable with relative URLs

Build CFURLResourceIsReachableRelative.c against CoreFoundation and run it under Darling. It creates and removes its own mkdtemp directory under /tmp and changes the working directory to `/`.

Checks:
1. A URL relative to a base directory is reachable when the file it resolves to exists.
2. The same holds after a path component is appended to a relative directory URL, which keeps the base.
3. A relative URL to a missing file is not reachable and reports an error.

Before the change the relative path was checked against the working directory, so checks 1 and 2 fail.
