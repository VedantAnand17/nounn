/* Pasteboard and Cmd+V. Every call belongs to the main thread. The rules live in inject.blood. */
#import <AppKit/AppKit.h>
#import <Carbon/Carbon.h>

/* The same number as in os/macos/hotkeys/hotkeys.h. Blood keeps C includes inside a package. */
#define VX_INJECTION_TAG INT64_C(0x564f58505454)

enum { OK = 0, E_LOST = -3, E_ARG = -4, E_NOMEM = -8 };
/* A larger clipboard is left alone: reading it all would stall the main loop. */
enum { SAVE_MAX = 16 * 1024 * 1024 };

/* Agreed between clipboard managers and password managers, see nspasteboard.org. */
static NSString *const TRANSIENT = @"org.nspasteboard.TransientType";
static NSString *const CONCEALED = @"org.nspasteboard.ConcealedType";

@interface NounnBoard : NSObject
@property(strong) NSPasteboard *board;
@property(strong) NSArray<NSPasteboardItem *> *saved;
@property BOOL scratch;
@end
@implementation NounnBoard
@end

static NounnBoard *board_of(uint64_t handle) { return (__bridge NounnBoard *)(void *)(uintptr_t)handle; }

/* `scratch` is a private pasteboard for tests. */
uint64_t vx_mac_board_open(bool scratch) {
    @autoreleasepool {
        NounnBoard *b = [NounnBoard new];
        b.scratch = scratch;
        b.board = scratch ? [NSPasteboard pasteboardWithUniqueName] : [NSPasteboard generalPasteboard];
        return (uint64_t)(uintptr_t)CFBridgingRetain(b);
    }
}

void vx_mac_board_close(uint64_t handle) {
    if (!handle) return;
    @autoreleasepool {
        NounnBoard *b = CFBridgingRelease((void *)(uintptr_t)handle);
        if (b.scratch) [b.board releaseGlobally];
    }
}

/* Keeps a copy of everything on the pasteboard. False if there is nothing that may come back. */
bool vx_mac_board_save(uint64_t handle) {
    @autoreleasepool {
        NounnBoard *b = board_of(handle);
        b.saved = nil;
        if ([b.board.types containsObject:CONCEALED] || [b.board.types containsObject:TRANSIENT]) return false;
        NSMutableArray<NSPasteboardItem *> *copies = [NSMutableArray array];
        NSUInteger bytes = 0;
        for (NSPasteboardItem *item in b.board.pasteboardItems) {
            NSPasteboardItem *copy = [NSPasteboardItem new];
            for (NSPasteboardType type in item.types) {
                NSData *data = [item dataForType:type];
                if (!data) continue;
                bytes += data.length;
                if (bytes > SAVE_MAX) return false;
                [copy setData:data forType:type];
            }
            if (copy.types.count > 0) [copies addObject:copy];
        }
        if (copies.count == 0) return false;
        b.saved = copies;
        return true;
    }
}

/* Returns the new generation, or a negative error. */
int64_t vx_mac_board_write(uint64_t handle, const uint8_t *text, size_t n, bool transient) {
    @autoreleasepool {
        NounnBoard *b = board_of(handle);
        NSString *string = [[NSString alloc] initWithBytes:text length:n encoding:NSUTF8StringEncoding];
        if (!string) return E_ARG;
        NSPasteboardItem *item = [NSPasteboardItem new];
        [item setString:string forType:NSPasteboardTypeString];
        if (transient) [item setData:[NSData data] forType:TRANSIENT];
        NSInteger generation = [b.board clearContents];
        return [b.board writeObjects:@[ item ]] ? generation : E_LOST;
    }
}

int64_t vx_mac_board_generation(uint64_t handle) { return board_of(handle).board.changeCount; }

/* Puts the copy back, unless anyone has written since `generation`. */
int32_t vx_mac_board_restore(uint64_t handle, int64_t generation) {
    @autoreleasepool {
        NounnBoard *b = board_of(handle);
        NSArray<NSPasteboardItem *> *saved = b.saved;
        b.saved = nil;
        if (!saved || b.board.changeCount != generation) return E_LOST;
        [b.board clearContents];
        return [b.board writeObjects:saved] ? OK : E_LOST;
    }
}

/* Tests only: the text on the pasteboard, or a negative length without one. */
int64_t vx_mac_board_test_read(uint64_t handle, uint8_t *out, size_t cap) {
    @autoreleasepool {
        NSData *data = [[board_of(handle).board stringForType:NSPasteboardTypeString] dataUsingEncoding:NSUTF8StringEncoding];
        if (!data) return E_LOST;
        [data getBytes:out length:MIN(cap, data.length)];
        return (int64_t)data.length;
    }
}

/* Password fields and `sudo` in a terminal turn this on. They drop synthetic keys. */
bool vx_mac_secure_input(void) { return IsSecureEventInputEnabled(); }

/* The system lists this permission under Accessibility. */
bool vx_mac_may_post(void) { return CGPreflightPostEventAccess(); }

/* The key that means V together with Command: 9 on most layouts, another one on Dvorak or AZERTY variants. */
static CGKeyCode key_v(void) {
    CGKeyCode found = kVK_ANSI_V;
    TISInputSourceRef source = TISCopyCurrentASCIICapableKeyboardLayoutInputSource();
    if (!source) return found;
    CFDataRef data = TISGetInputSourceProperty(source, kTISPropertyUnicodeKeyLayoutData);
    if (data) {
        const UCKeyboardLayout *layout = (const UCKeyboardLayout *)CFDataGetBytePtr(data);
        for (UInt16 code = 0; code < 128; code++) {
            UInt32 dead = 0;
            UniChar chars[4];
            UniCharCount count = 0;
            OSStatus status = UCKeyTranslate(layout, code, kUCKeyActionDown, (cmdKey >> 8) & 0xFF, LMGetKbdType(),
                                             kUCKeyTranslateNoDeadKeysMask, &dead, 4, &count, chars);
            if (status == noErr && count == 1 && chars[0] == 'v') {
                found = code;
                break;
            }
        }
    }
    CFRelease(source);
    return found;
}

/* The flags say Command and nothing else, whatever keys the user still holds. */
bool vx_mac_press_paste(void) {
    CGEventSourceRef source = CGEventSourceCreate(kCGEventSourceStatePrivate);
    CGKeyCode v = key_v();
    CGEventRef down = CGEventCreateKeyboardEvent(source, v, true);
    CGEventRef up = CGEventCreateKeyboardEvent(source, v, false);
    bool ok = down && up;
    if (ok) {
        CGEventSetFlags(down, kCGEventFlagMaskCommand);
        CGEventSetFlags(up, kCGEventFlagMaskCommand);
        /* Our own tap lets these through without looking at them. */
        CGEventSetIntegerValueField(down, kCGEventSourceUserData, VX_INJECTION_TAG);
        CGEventSetIntegerValueField(up, kCGEventSourceUserData, VX_INJECTION_TAG);
        CGEventPost(kCGSessionEventTap, down);
        CGEventPost(kCGSessionEventTap, up);
    }
    if (down) CFRelease(down);
    if (up) CFRelease(up);
    if (source) CFRelease(source);
    return ok;
}
