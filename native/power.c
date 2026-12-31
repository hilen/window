#include "input.h"
#include <IOKit/pwr_mgt/IOPMLib.h>
__asm__(".linker_option \"-framework\", \"IOKit\"");

static IOPMAssertionID display_hold = kIOPMNullAssertionID;
static unsigned display_requests;
static bool app_active = true;

static bool apply_display_hold(void) {
    if (display_requests && app_active) {
        if (display_hold != kIOPMNullAssertionID) return true;
        return IOPMAssertionCreateWithName(kIOPMAssertionTypePreventUserIdleDisplaySleep,
            kIOPMAssertionLevelOn, CFSTR("hilen app keeps the screen on"), &display_hold) == kIOReturnSuccess;
    }
    if (display_hold == kIOPMNullAssertionID) return true;
    if (IOPMAssertionRelease(display_hold) != kIOReturnSuccess) return false;
    display_hold = kIOPMNullAssertionID;
    return true;
}

bool hl_screen_acquire(void) {
    display_requests++;
    if (apply_display_hold()) return true;
    display_requests--;
    return false;
}

void hl_screen_release(void) {
    if (display_requests) display_requests--;
    apply_display_hold();
}

bool hl_screen_awake(void) {
    return display_hold != kIOPMNullAssertionID;
}

void hl_screen_active(bool active) {
    app_active = active;
    apply_display_hold();
}
