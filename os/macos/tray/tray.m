/* The menu bar icon, notifications, and the wait of the main loop. AppKit wants all of it on the
 * main thread and between two waits, so nothing here starts a thread or calls into Blood. */
#import <AppKit/AppKit.h>
#import <UserNotifications/UserNotifications.h>

enum { OK = 0, E_UNSUPPORTED = -2, E_LOST = -3, E_ARG = -4 };
enum { TOGGLE = 1, SETTINGS = 2, QUIT = 3, QUEUE = 8 };

@interface NounnTray : NSObject <NSApplicationDelegate>
@property(strong) NSStatusItem *item;
@property(strong) NSMutableArray<NSNumber *> *commands;
@property(strong) id<NSObject> awake;
@end

@implementation NounnTray
- (void)push:(NSInteger)command {
    if (self.commands.count < QUEUE) [self.commands addObject:@(command)];
}
- (void)choose:(NSMenuItem *)sender { [self push:sender.tag]; }

/* Someone opened the running app again, from Finder or Spotlight. */
- (BOOL)applicationShouldHandleReopen:(NSApplication *)app hasVisibleWindows:(BOOL)visible {
    (void)app, (void)visible;
    [self push:SETTINGS];
    return NO;
}
@end

static NounnTray *tray_of(uint64_t handle) { return (__bridge NounnTray *)(void *)(uintptr_t)handle; }

static void add(NSMenu *menu, NounnTray *target, NSString *title, NSInteger command) {
    NSMenuItem *item = [menu addItemWithTitle:title action:@selector(choose:) keyEquivalent:@""];
    item.target = target;
    item.tag = command;
}

/* Quitting from outside, as at logout, ends the process inside AppKit. That is as safe as a crash:
 * the children see their pipes close, and the socket and database expect it. */
uint64_t vx_mac_tray_open(void) {
    @autoreleasepool {
        NounnTray *t = [NounnTray new];
        t.commands = [NSMutableArray array];
        /* App Nap would slow the timers of an app without windows. The Mac may still sleep. */
        t.awake = [NSProcessInfo.processInfo beginActivityWithOptions:NSActivityUserInitiatedAllowingIdleSystemSleep
                                                              reason:@"Waiting for the dictation key"];
        NSApplication *app = [NSApplication sharedApplication];
        app.delegate = t;
        [app setActivationPolicy:NSApplicationActivationPolicyAccessory];
        [app finishLaunching];
        t.item = [[NSStatusBar systemStatusBar] statusItemWithLength:NSSquareStatusItemLength];
        NSMenu *menu = [NSMenu new];
        add(menu, t, @"Start or stop dictation", TOGGLE);
        add(menu, t, @"Settings...", SETTINGS);
        [menu addItem:[NSMenuItem separatorItem]];
        add(menu, t, @"Quit Nounn", QUIT);
        t.item.menu = menu;
        return (uint64_t)(uintptr_t)CFBridgingRetain(t);
    }
}

void vx_mac_tray_close(uint64_t handle) {
    if (!handle) return;
    @autoreleasepool {
        NounnTray *t = CFBridgingRelease((void *)(uintptr_t)handle);
        [NSProcessInfo.processInfo endActivity:t.awake];
        NSApplication.sharedApplication.delegate = nil;
        [[NSStatusBar systemStatusBar] removeStatusItem:t.item];
    }
}

/* Idle, listening, working, error. */
int32_t vx_mac_tray_show(uint64_t handle, int32_t face) {
    @autoreleasepool {
        NSArray<NSString *> *symbols = @[ @"mic", @"mic.fill", @"ellipsis.circle", @"exclamationmark.triangle" ];
        NSArray<NSString *> *labels = @[ @"Nounn", @"Nounn is listening", @"Nounn is working", @"Nounn has a problem" ];
        if (face < 0 || (NSUInteger)face >= symbols.count) return E_ARG;
        NSString *label = labels[(NSUInteger)face];
        NSImage *image = [NSImage imageWithSystemSymbolName:symbols[(NSUInteger)face] accessibilityDescription:label];
        if (!image) return E_LOST;
        image.template = YES;
        NSStatusBarButton *button = tray_of(handle).item.button;
        button.image = image;
        button.toolTip = label;
        return OK;
    }
}

/* The oldest unread command, or 0. */
int32_t vx_mac_tray_next(uint64_t handle) {
    @autoreleasepool {
        NSMutableArray<NSNumber *> *commands = tray_of(handle).commands;
        NSNumber *first = commands.firstObject;
        if (!first) return 0;
        [commands removeObjectAtIndex:0];
        return first.intValue;
    }
}

bool vx_mac_tray_visible(uint64_t handle) { return tray_of(handle).item.visible; }

/* Tests only: what a click on the n-th entry does. */
void vx_mac_tray_test_click(uint64_t handle, int32_t index) {
    @autoreleasepool { [tray_of(handle).item.menu performActionForItemAtIndex:index]; }
}

/* The first one asks the user. Whether it showed is not reported, as on every other system. */
int32_t vx_mac_notify(const uint8_t *title, size_t title_len, const uint8_t *body, size_t body_len) {
    @autoreleasepool {
        /* Outside an app bundle the notification centre throws. */
        if (!NSBundle.mainBundle.bundleIdentifier) return E_UNSUPPORTED;
        UNMutableNotificationContent *content = [UNMutableNotificationContent new];
        NSString *heading = [[NSString alloc] initWithBytes:title length:title_len encoding:NSUTF8StringEncoding];
        NSString *text = [[NSString alloc] initWithBytes:body length:body_len encoding:NSUTF8StringEncoding];
        if (!heading || !text) return E_ARG;
        content.title = heading;
        content.body = text;
        UNNotificationRequest *request = [UNNotificationRequest requestWithIdentifier:NSUUID.UUID.UUIDString content:content trigger:nil];
        UNUserNotificationCenter *centre = [UNUserNotificationCenter currentNotificationCenter];
        [centre requestAuthorizationWithOptions:UNAuthorizationOptionAlert
                              completionHandler:^(BOOL granted, NSError *error) {
                                  (void)error;
                                  if (granted) [centre addNotificationRequest:request withCompletionHandler:nil];
                              }];
        return OK;
    }
}

/* Ends the wait below: only an event does. */
static void woken(CFFileDescriptorRef source, CFOptionFlags flags, void *context) {
    (void)source, (void)flags, (void)context;
    NSEvent *event = [NSEvent otherEventWithType:NSEventTypeApplicationDefined
                                        location:NSZeroPoint
                                   modifierFlags:0
                                       timestamp:0
                                    windowNumber:0
                                         context:nil
                                         subtype:0
                                           data1:0
                                           data2:0];
    [NSApp postEvent:event atStart:YES];
}

/* Handles AppKit events until one of `fds` is readable, an event has come, or the time is over.
 * A negative timeout waits for ever. An open menu keeps the wait busy until it closes. */
void vx_mac_wait(const int32_t *fds, size_t count, int64_t timeout_ns) {
    @autoreleasepool {
        NSApplication *app = [NSApplication sharedApplication];
        CFFileDescriptorRef sources[16];
        size_t open = 0;
        for (size_t i = 0; i < count && open < 16; i++) {
            CFFileDescriptorRef source = CFFileDescriptorCreate(NULL, fds[i], false, woken, NULL);
            if (!source) continue;
            CFFileDescriptorEnableCallBacks(source, kCFFileDescriptorReadCallBack);
            CFRunLoopSourceRef loop = CFFileDescriptorCreateRunLoopSource(NULL, source, 0);
            CFRunLoopAddSource(CFRunLoopGetMain(), loop, kCFRunLoopCommonModes);
            CFRelease(loop);
            sources[open++] = source;
        }
        NSDate *until = timeout_ns < 0 ? NSDate.distantFuture : [NSDate dateWithTimeIntervalSinceNow:(double)timeout_ns / 1e9];
        NSEvent *event;
        while ((event = [app nextEventMatchingMask:NSEventMaskAny untilDate:until inMode:NSDefaultRunLoopMode dequeue:YES])) {
            [app sendEvent:event];
            until = NSDate.distantPast;
        }
        for (size_t i = 0; i < open; i++) {
            CFFileDescriptorInvalidate(sources[i]);
            CFRelease(sources[i]);
        }
    }
}
