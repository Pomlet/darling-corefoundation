# Forwarding to a class without methodSignatureForSelector:

Build forwarding-without-method-signature.m against Foundation (ARC or MRC) and run it under Darling. A child process sends an unknown selector to an instance of a root class that implements nothing; it must abort and print the class and selector. A root class that implements only doesNotRecognizeSelector: must get that call with the selector.

Installed baseline: the child overflows its stack (SIGSEGV) and prints nothing; candidate: zero failures.
