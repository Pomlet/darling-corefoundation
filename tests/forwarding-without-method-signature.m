// Copyright (C) 2026 Lubos Dolezel
//
// QUIRK: an unrecognized selector sent to an object whose class does not implement
// methodSignatureForSelector: (a root class other than NSObject, like a Swift class that does not
// inherit from NSObject) is reported with the selector and stops the process, instead of forwarding
// methodSignatureForSelector: itself until the stack overflows; a class that implements
// doesNotRecognizeSelector: gets that call instead (see the QUIRK comment in ___forwarding___).
#import <Foundation/Foundation.h>
#include <objc/message.h>
#include <objc/runtime.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

OBJC_ROOT_CLASS
@interface Bare
@end
@implementation Bare
@end

static SEL rejected;

OBJC_ROOT_CLASS
@interface Rejecting
@end
@implementation Rejecting
- (void)doesNotRecognizeSelector:(SEL)selector
{
    rejected = selector;
    [NSException raise:NSInvalidArgumentException format:@"rejected %s", sel_getName(selector)];
}
@end

static int failures;

static void report(const char *label, int ok)
{
    printf("%s %s\n", ok ? "PASS" : "FAIL", label);
    if (!ok)
        failures++;
}

int main(void)
{
    int pipefd[2];
    pipe(pipefd);
    pid_t child = fork();
    if (child == 0)
    {
        dup2(pipefd[1], 2);
        id bare = class_createInstance(objc_getClass("Bare"), 0);
        ((void (*)(id, SEL))objc_msgSend)(bare, sel_registerName("frobnicate"));
        _exit(0);
    }
    close(pipefd[1]);
    char output[4096] = { 0 };
    size_t used = 0;
    ssize_t got;
    while (used < sizeof output - 1 && (got = read(pipefd[0], output + used, sizeof output - 1 - used)) > 0)
        used += got;
    int status = 0;
    waitpid(child, &status, 0);
    report("a bare root class stops with SIGABRT", WIFSIGNALED(status) && WTERMSIG(status) == SIGABRT);
    report("the report names the class and selector", strstr(output, "Unrecognized selector -[Bare frobnicate]") != NULL);
    report("the report warns about methodSignatureForSelector:",
          strstr(output, "does not implement methodSignatureForSelector: -- trouble ahead") != NULL);

    @autoreleasepool
    {
        NSString *name = nil;
        @try
        {
            ((void (*)(id, SEL))objc_msgSend)(class_createInstance(objc_getClass("Rejecting"), 0), sel_registerName("frobnicate"));
        }
        @catch (NSException *e)
        {
            name = e.name;
        }
        report("doesNotRecognizeSelector: gets the selector", rejected == sel_registerName("frobnicate"));
        report("its exception propagates", [name isEqualToString:NSInvalidArgumentException]);
    }
    return failures != 0;
}
