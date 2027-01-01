/* What the user has allowed, and the way to the switches. */
#import <AVFoundation/AVFoundation.h>
#import <AppKit/AppKit.h>
#import <ApplicationServices/ApplicationServices.h>
#import <IOKit/hidsystem/IOHIDLib.h>
#import <ServiceManagement/ServiceManagement.h>

/* Same order as `nounn.contracts.Permission`. */
enum { MICROPHONE = 0, INPUT_MONITORING = 1, ACCESSIBILITY = 2 };
/* What permissions.blood maps. */
enum { UNKNOWN = 0, GRANTED = 1, DENIED = 2 };
enum { LOGIN_DISABLED = 0, LOGIN_ENABLED = 1, LOGIN_APPROVAL = 2, LOGIN_UNAVAILABLE = 3 };

int32_t vx_mac_permission(int32_t kind) {
    if (kind == MICROPHONE) {
        switch ([AVCaptureDevice authorizationStatusForMediaType:AVMediaTypeAudio]) {
        case AVAuthorizationStatusAuthorized: return GRANTED;
        case AVAuthorizationStatusNotDetermined: return UNKNOWN;
        default: return DENIED;
        }
    }
    /* The question that hotkeys.c asks before it opens the tap. */
    if (kind == ACCESSIBILITY) return AXIsProcessTrusted() ? GRANTED : DENIED;
    switch (IOHIDCheckAccess(kIOHIDRequestTypeListenEvent)) {
    case kIOHIDAccessTypeGranted: return GRANTED;
    case kIOHIDAccessTypeDenied: return DENIED;
    default: return UNKNOWN;
    }
}

/* Shows the dialog of the system, which appears once per permission and answers later. */
void vx_mac_permission_request(int32_t kind) {
    if (kind == MICROPHONE) {
        [AVCaptureDevice requestAccessForMediaType:AVMediaTypeAudio completionHandler:^(BOOL granted) { (void)granted; }];
    } else if (kind == INPUT_MONITORING) {
        IOHIDRequestAccess(kIOHIDRequestTypeListenEvent);
    }
}

/* Opens the pane of System Settings with the switch. */
bool vx_mac_permission_pane(int32_t kind) {
    @autoreleasepool {
        /* The prompt also puts the app on the list, so that there is a switch to turn on. */
        if (kind == ACCESSIBILITY) AXIsProcessTrustedWithOptions((__bridge CFDictionaryRef)@{(__bridge id)kAXTrustedCheckOptionPrompt : @YES});
        NSArray<NSString *> *panes = @[ @"Privacy_Microphone", @"Privacy_ListenEvent", @"Privacy_Accessibility" ];
        NSString *link = [@"x-apple.systempreferences:com.apple.preference.security?" stringByAppendingString:panes[(NSUInteger)kind]];
        return [[NSWorkspace sharedWorkspace] openURL:[NSURL URLWithString:link]];
    }
}

/* Only an app bundle can be a login item. */
int32_t vx_mac_login(void) {
    if (@available(macOS 13.0, *)) {
        @autoreleasepool {
            if (![NSBundle.mainBundle.bundlePath.pathExtension isEqualToString:@"app"]) return LOGIN_UNAVAILABLE;
            switch (SMAppService.mainAppService.status) {
            case SMAppServiceStatusEnabled: return LOGIN_ENABLED;
            case SMAppServiceStatusRequiresApproval: return LOGIN_APPROVAL;
            case SMAppServiceStatusNotRegistered: return LOGIN_DISABLED;
            /* A bundle that never registered can be unknown too. Registering it tells. */
            case SMAppServiceStatusNotFound: return LOGIN_DISABLED;
            }
        }
    }
    return LOGIN_UNAVAILABLE;
}

/* False if macOS refused. Only the user can approve, so a registration that waits for it leads there. */
bool vx_mac_login_set(bool enabled) {
    if (@available(macOS 13.0, *)) {
        @autoreleasepool {
            SMAppService *app = SMAppService.mainAppService;
            NSError *error = nil;
            if (!enabled) {
                return [app unregisterAndReturnError:&error] || app.status == SMAppServiceStatusNotRegistered ||
                       app.status == SMAppServiceStatusNotFound;
            }
            bool done = [app registerAndReturnError:&error];
            if (app.status != SMAppServiceStatusRequiresApproval) return done;
            [SMAppService openSystemSettingsLoginItems];
            return true;
        }
    }
    return false;
}
