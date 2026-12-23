// Side cameras (SideView, iDrive macro app 11; night vision 12) over CarPlay / Android Auto: who owns the return.
// Pure logic, used by aa_entry_plugin.cpp on the HMI thread; host test test_side_view_state_host.cpp. No allocation,
// no clock, gcc 4.4. Method taken from PCichowczyc/nbt-aacp (branch kammelleon-base, side_close.cpp and
// oe_hooks_conn.cpp, GPL-3.0); added here: "the driver chose iDrive meanwhile" cancels the return.
#ifndef SIDE_VIEW_STATE_HPP
#define SIDE_VIEW_STATE_HPP

namespace sideview {

enum { kPdcApp = 10, kSideApp = 11, kNightApp = 12, kFocusMinMs = 1500 };

inline bool isCameraApp(int a) { return a == kSideApp || a == kNightApp; }
inline bool isMacroApp(int a) { return a >= kPdcApp && a <= kNightApp; }

struct State {
    int app;             // 0: no camera screen, else 11 / 12
    int from;            // iDrive's active application when it opened
    bool owner;          // our page was on screen: we bring it back
    long long openedMs;
    State() : app(0), from(-1), owner(false), openedMs(0) {}
    void reset() { app = 0; from = -1; owner = false; openedMs = 0; }
};

struct Close {
    bool callStock;      // run iDrive's own activateMacroApplication(app, false)
    bool cameraOff;      // remove /fs/ram3/nbt-aa-camera
    bool backToPhone;    // then switch to our hold page
};

// iDrive opens a macro application. true: the camera flag has to be written (before iDrive's own call)
inline bool open(State& s, int macroApp, int curApp, bool pageFocused, long long nowMs)
{
    if (!isCameraApp(macroApp))
        return false;    // the parking screen over the side cameras keeps what is recorded
    if (!s.app || pageFocused) {
        s.from = curApp;
        s.owner = pageFocused;
        s.openedMs = nowMs;
    }
    s.app = macroApp;
    return true;
}

// the driver's page is wanted by us: opened from it, no iDrive key since, iDrive still on the same application
inline bool owns(const State& s, int curApp, bool driverLeft)
{
    return s.app && s.owner && !driverLeft && (curApp == s.from || isMacroApp(curApp));
}

// iDrive closes camera application 11 / 12
inline Close close(State& s, int macroApp, int curApp, bool pageFocused, bool cameraFlag, bool driverLeft)
{
    Close c = {true, false, false};
    if (!isCameraApp(macroApp))
        return c;
    if (macroApp == kSideApp && !cameraFlag && pageFocused) {   // closed a second time: stock would jump to MEDIA
        c.callStock = false;
        s.reset();
        return c;
    }
    c.backToPhone = owns(s, curApp, driverLeft);
    c.cameraOff = true;
    s.reset();
    return c;
}

// the one getActiveApplication() call of CMacroKeysController::onSideViewStatus: the answer to give it
inline int activeAppFor(const State& s, int curApp, bool driverLeft)
{
    return s.app == kSideApp && s.owner && !driverLeft && curApp == s.from ? kSideApp : curApp;
}

// our page got the focus: the camera screen is gone even without a close. true: remove the camera flag. Not in the
// first moments: a late focus event while the camera is coming up must not let our picture back over it
inline bool pageFocused(State& s, long long nowMs)
{
    if (!s.app || nowMs - s.openedMs < kFocusMinMs)
        return false;
    s.reset();
    return true;
}

// no focus requests, MENU keys or call-screen steps of ours while a camera screen is up
inline bool blocksOurRequests(const State& s, bool driverLeft) { return s.app && !driverLeft; }

}   // namespace sideview
#endif
