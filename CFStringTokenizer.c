//
//  CFStringTokenizer.c
//  CoreFoundation
//
//  Copyright (c) 2014 Apportable. All rights reserved.
//

#include "CFBase.h"
#include "CFRuntime.h"
#include "CFStringTokenizer.h"
#include <stdlib.h>
#include <unicode/ubrk.h>
#include <unicode/uchar.h>
#include <unicode/ustring.h>
#include <unicode/utf16.h>

#define TYPE_MASK 0x000000FF

struct __CFStringTokenizer {
    CFRuntimeBase _base;
    CFStringRef _string;
    CFRange _range;
    CFOptionFlags _options;
    CFLocaleRef _locale;
    UBreakIterator *_break_itr;
    UChar *_text; // owned UTF-16 text; the break iterator keeps a pointer to it
    CFRange _token; // the current token, {kCFNotFound, 0} when there is none
};

static void __CFStringTokenizerDeallocate(CFTypeRef cf) {
    struct __CFStringTokenizer *tokenizer = (struct __CFStringTokenizer *)cf;
    if (tokenizer->_string) {
        CFRelease(tokenizer->_string);
    }

    if (tokenizer->_locale) {
        CFRelease(tokenizer->_locale);
    }

    if (tokenizer->_break_itr) {
        ubrk_close(tokenizer->_break_itr);
    }

    free(tokenizer->_text);
}

static UChar *__CFStringTokenizerCopyText(CFStringRef string, CFIndex len) {
    UChar *text = malloc((len + 1) * sizeof(UChar));
    if (text == NULL) {
        return NULL;
    }
    CFStringGetCharacters(string, CFRangeMake(0, len), (UniChar *)text);
    text[len] = 0;
    return text;
}

// GUESS: a paragraph token runs up to and including its separator, and the separators are CR, LF,
// CRLF and U+2029 (not NEL or U+2028). The separator set is the one CFStringGetParagraphBounds uses
// in this repository (isALineSeparatorTypeCharacter with includeLineEndings false, CFString.c)
// and documents publicly; the tokenizer reference says neither for the paragraph unit.
static UBreakIterator *__CFStringTokenizerOpenParagraphIterator(const UChar *text, CFIndex len) {
    static const char rules[] = "$Sep = [\\u000A\\u000D\\u2029];\n"
                                "[^$Sep]* (\\u000D \\u000A | $Sep) | [^$Sep]+;\n";
    UChar urules[sizeof(rules)];
    u_uastrcpy(urules, rules);
    UParseError parseError;
    UErrorCode err = U_ZERO_ERROR;
    return ubrk_openRules(urules, -1, text, len, &parseError, &err);
}

static CFStringTokenizerTokenType __CFStringTokenizerInvalidateToken(struct __CFStringTokenizer *tokenizer) {
    tokenizer->_token = CFRangeMake(kCFNotFound, 0);
    return kCFStringTokenizerTokenNone;
}

static Boolean __CFStringTokenizerHasDigit(const UChar *text, int32_t start, int32_t end) {
    int32_t i = start;
    while (i < end) {
        UChar32 c;
        U16_NEXT(text, i, end, c);
        if (u_isdigit(c)) {
            return true;
        }
    }
    return false;
}

// Classifies the segment [start, end) the break iterator just produced; status is its ICU rule
// status. Returns kCFStringTokenizerTokenNone for a segment that is not a token of the unit.
// GUESS: kCFStringTokenizerUnitWord skips the segments ICU gives no word status (white space,
// punctuation, symbols); the reference only says that UnitWordBoundary also returns the space
// between words. The number mask ("appears to contain a number") is set for a token that
// contains a decimal digit (general category Nd), for both word units.
static CFStringTokenizerTokenType __CFStringTokenizerSegmentType(struct __CFStringTokenizer *tokenizer, int32_t status, int32_t start, int32_t end) {
    CFOptionFlags unit = tokenizer->_options & TYPE_MASK;
    if (unit != kCFStringTokenizerUnitWord && unit != kCFStringTokenizerUnitWordBoundary) {
        return kCFStringTokenizerTokenNormal;
    }

    if (status >= UBRK_WORD_NONE && status < UBRK_WORD_NONE_LIMIT && unit == kCFStringTokenizerUnitWord) {
        return kCFStringTokenizerTokenNone;
    }
    if (__CFStringTokenizerHasDigit(tokenizer->_text, start, end)) {
        return kCFStringTokenizerTokenNormal | kCFStringTokenizerTokenHasHasNumbersMask;
    }
    return kCFStringTokenizerTokenNormal;
}

static CFTypeID __kCFStringTokenizerTypeID = _kCFRuntimeNotATypeID;

static const CFRuntimeClass __CFStringTokenizerClass = {
    _kCFRuntimeScannedObject,
    "CFStringTokenizer",
    NULL,   // init
    NULL,   // copy
    __CFStringTokenizerDeallocate,
    NULL,   // __CFStringTokenizerEqual,
    NULL,   // __CFStringTokenizerHash,
    NULL,   // 
    NULL
};

void __CFStringTokenizerInitialize(void) {
    __kCFStringTokenizerTypeID = _CFRuntimeRegisterClass(&__CFStringTokenizerClass);
}


CFTypeID CFStringTokenizerGetTypeID(void) {
    if (__kCFStringTokenizerTypeID == _kCFRuntimeNotATypeID) {
        __CFStringTokenizerInitialize();
    }
    return __kCFStringTokenizerTypeID;
}

#define BUFFER_SIZE 768

CFStringTokenizerRef CFStringTokenizerCreate(CFAllocatorRef allocator, CFStringRef string, CFRange range, CFOptionFlags options, CFLocaleRef locale) {
    CFIndex size = sizeof(struct __CFStringTokenizer) - sizeof(CFRuntimeBase);
    struct __CFStringTokenizer *tokenizer = (struct __CFStringTokenizer *)_CFRuntimeCreateInstance(allocator, CFStringTokenizerGetTypeID(), size, NULL);
    tokenizer->_string = CFStringCreateCopy(allocator, string);
    tokenizer->_range = range;
    tokenizer->_options = options;
    if (locale == NULL) {
        tokenizer->_locale = CFLocaleCopyCurrent();
    } else {
        tokenizer->_locale = CFRetain(locale);
    }


    CFStringRef localeName = locale ? CFLocaleGetIdentifier(locale) : CFSTR("");
    char buffer[BUFFER_SIZE];
    const char *cstr = CFStringGetCStringPtr(localeName, kCFStringEncodingASCII);
    if (NULL == cstr) {
        if (CFStringGetCString(localeName, buffer, BUFFER_SIZE, kCFStringEncodingASCII)) {
            cstr = buffer;
        }
    }

    if (NULL == cstr) {
        CFRelease((CFTypeRef)tokenizer);
        return NULL;
    }

    UBreakIteratorType type;
    // UBRK_CHARACTER, UBRK_WORD, UBRK_LINE, UBRK_SENTENCE
    switch (options & TYPE_MASK) { // mask off the high bits since they can be options
        case kCFStringTokenizerUnitWord:
        case kCFStringTokenizerUnitWordBoundary:
            type = UBRK_WORD;
            break;
        case kCFStringTokenizerUnitSentence:
            type = UBRK_SENTENCE;
            break;
        case kCFStringTokenizerUnitParagraph: // opened from rules below
            break;
        case kCFStringTokenizerUnitLineBreak:
            type = UBRK_LINE;
            break;
    }

    CFIndex len = CFStringGetLength(string);
    tokenizer->_text = __CFStringTokenizerCopyText(string, len);
    if (tokenizer->_text == NULL) {
        CFRelease(tokenizer);
        return NULL;
    }
    if ((options & TYPE_MASK) == kCFStringTokenizerUnitParagraph) {
        tokenizer->_break_itr = __CFStringTokenizerOpenParagraphIterator(tokenizer->_text, len);
    } else {
        UErrorCode err = U_ZERO_ERROR;
        tokenizer->_break_itr = ubrk_open(type, cstr, tokenizer->_text, len, &err);
    }

    if (tokenizer->_break_itr == NULL) {
        CFRelease(tokenizer);
        return NULL;
    }

    __CFStringTokenizerInvalidateToken(tokenizer);
    return tokenizer;
}

CFStringRef CFStringTokenizerCopyBestStringLanguage(CFStringRef string, CFRange range) {
    if (!string)
        return NULL;

    CFIndex length = CFStringGetLength(string);
    if (range.location < 0 || range.location > length)
        return NULL;
    if (range.length < 0 || range.location + range.length > length)
        range.length = length - range.location;

    CFIndex han = 0, kana = 0, hangul = 0, cyrillic = 0, arabic = 0;
    CFIndex hebrew = 0, devanagari = 0, thai = 0, greek = 0, latin = 0;
    for (CFIndex index = range.location; index < range.location + range.length; ++index) {
        UniChar character = CFStringGetCharacterAtIndex(string, index);
        if ((character >= 0x4e00 && character <= 0x9fff) ||
            (character >= 0x3400 && character <= 0x4dbf)) han++;
        else if ((character >= 0x3040 && character <= 0x30ff) ||
                 (character >= 0x31f0 && character <= 0x31ff)) kana++;
        else if (character >= 0xac00 && character <= 0xd7af) hangul++;
        else if (character >= 0x0400 && character <= 0x052f) cyrillic++;
        else if ((character >= 0x0600 && character <= 0x06ff) ||
                 (character >= 0x0750 && character <= 0x077f)) arabic++;
        else if (character >= 0x0590 && character <= 0x05ff) hebrew++;
        else if (character >= 0x0900 && character <= 0x097f) devanagari++;
        else if (character >= 0x0e00 && character <= 0x0e7f) thai++;
        else if (character >= 0x0370 && character <= 0x03ff) greek++;
        else if ((character >= 'A' && character <= 'Z') ||
                 (character >= 'a' && character <= 'z') ||
                 (character >= 0x00c0 && character <= 0x024f)) latin++;
    }

    CFStringRef language = CFSTR("en");
    if (kana > 0) language = CFSTR("ja");
    else if (hangul > 0) language = CFSTR("ko");
    else if (han > 0) language = CFSTR("zh");
    else if (cyrillic > latin) language = CFSTR("ru");
    else if (arabic > latin) language = CFSTR("ar");
    else if (hebrew > latin) language = CFSTR("he");
    else if (devanagari > latin) language = CFSTR("hi");
    else if (thai > latin) language = CFSTR("th");
    else if (greek > latin) language = CFSTR("el");
    return CFRetain(language);
}

void CFStringTokenizerSetString(CFStringTokenizerRef tokenizer, CFStringRef string, CFRange range) {

#warning TODO: range is not handled currently

    CFIndex len = CFStringGetLength(string);
    UChar *text = __CFStringTokenizerCopyText(string, len);
    if (text == NULL) {
        return;
    }
    UErrorCode err = U_ZERO_ERROR;
    ubrk_setText(tokenizer->_break_itr, text, len, &err);
    if (U_FAILURE(err)) {
        free(text);
        return;
    }
    free(tokenizer->_text);
    tokenizer->_text = text;
    __CFStringTokenizerInvalidateToken(tokenizer);
}

CFStringTokenizerTokenType CFStringTokenizerGoToTokenAtIndex(CFStringTokenizerRef tokenizer, CFIndex index) {
    if (index < 0) {
        return __CFStringTokenizerInvalidateToken(tokenizer);
    }
    int32_t end = ubrk_following(tokenizer->_break_itr, index);
    if (end == UBRK_DONE) {
        return __CFStringTokenizerInvalidateToken(tokenizer);
    }

    // the status describes the segment that ends at end; read it before moving the iterator
    int32_t status = ubrk_getRuleStatus(tokenizer->_break_itr);
    int32_t start = ubrk_previous(tokenizer->_break_itr);
    ubrk_next(tokenizer->_break_itr);
    CFStringTokenizerTokenType type = __CFStringTokenizerSegmentType(tokenizer, status, start, end);
    if (type == kCFStringTokenizerTokenNone) {
        // GUESS: an index inside a segment the unit skips finds no token and leaves the iterator after that segment.
        return __CFStringTokenizerInvalidateToken(tokenizer);
    }

    tokenizer->_token = CFRangeMake(start, end - start);
    return type;
}

CFStringTokenizerTokenType CFStringTokenizerAdvanceToNextToken(CFStringTokenizerRef tokenizer) {
    for (;;) {
        int32_t start = ubrk_current(tokenizer->_break_itr);
        int32_t end = ubrk_next(tokenizer->_break_itr);
        if (end == UBRK_DONE) {
            return __CFStringTokenizerInvalidateToken(tokenizer);
        }

        CFStringTokenizerTokenType type = __CFStringTokenizerSegmentType(tokenizer, ubrk_getRuleStatus(tokenizer->_break_itr), start, end);
        if (type != kCFStringTokenizerTokenNone) {
            tokenizer->_token = CFRangeMake(start, end - start);
            return type;
        }
    }
}

CFRange CFStringTokenizerGetCurrentTokenRange(CFStringTokenizerRef tokenizer) {
    return tokenizer->_token;
}

CFTypeRef CFStringTokenizerCopyCurrentTokenAttribute(CFStringTokenizerRef tokenizer, CFOptionFlags attribute) {
    // docs says this can validly return null, seems reasonable...
    return NULL;
}

CFIndex CFStringTokenizerGetCurrentSubTokens(CFStringTokenizerRef tokenizer, CFRange *ranges, CFIndex maxRangeLength, CFMutableArrayRef derivedSubTokens) {
    (void)ranges;
    (void)maxRangeLength;
    (void)derivedSubTokens;
    if (!tokenizer)
        return 0;
    /* ICU's break iterator does not expose Apple's linguistic compound-word
       database. A token without the HasSubTokens flag correctly has none. */
    return 0;
}
