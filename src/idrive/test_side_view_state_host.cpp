// Host test of side_view_state.hpp (no car, no iDrive: it checks the plugin's decisions, not HmiMain3D):
//   g++ -Wall -Wextra -Isrc/idrive src/idrive/test_side_view_state_host.cpp && ./a.out
#include <stdio.h>
#include "side_view_state.hpp"
using namespace sideview;
static int g_fail=0,g_checks=0;
static void check(bool ok,const char* what){++g_checks;printf("%s  %s\n",ok?"ok  ":"FAIL",what);if(!ok)++g_fail;}
enum { kHome=14, kRadio=2, kNav=4 };

int main(){
    { State s;   // press 1 and press 2 from our page
      check(open(s,kSideApp,kHome,true,1000),"press 1 from CarPlay: camera flag written");
      check(s.owner,"press 1: return recorded");
      check(activeAppFor(s,kHome,false)==kSideApp,"press 2: onSideViewStatus is told app 11, so iDrive closes it");
      Close c=close(s,kSideApp,kHome,false,true,false);
      check(c.callStock&&c.cameraOff&&c.backToPhone,"close: stock close, flag removed, back to CarPlay");
      check(s.app==0&&!s.owner,"close: state cleared");
      c=close(s,kSideApp,kHome,false,false,false);
      check(!c.backToPhone,"a repeated close does not switch a second time"); }
    { State s;   // auto-close by speed is the same close
      open(s,kSideApp,kHome,true,1000);
      check(close(s,kSideApp,kHome,false,true,false).backToPhone,"speed auto-close: back to CarPlay"); }
    { State s;   // not in CarPlay
      open(s,kSideApp,kRadio,false,1000);
      check(!s.owner,"opened from the radio: nothing recorded");
      check(activeAppFor(s,kRadio,false)==kRadio,"opened from the radio: iDrive gets its own answer");
      Close c=close(s,kSideApp,kRadio,false,true,false);
      check(c.callStock&&!c.backToPhone,"opened from the radio: never pulled into CarPlay");
      check(c.cameraOff,"opened from the radio: flag removed all the same"); }
    { State s;   // driver pressed MENU / NAV / MEDIA / TEL while the camera was up
      open(s,kSideApp,kHome,true,1000);
      check(activeAppFor(s,kHome,true)==kHome,"iDrive key meanwhile: no spoofed answer");
      check(!close(s,kSideApp,kHome,false,true,true).backToPhone,"iDrive key meanwhile: no return"); }
    { State s;   // application changed without a key we saw
      open(s,kSideApp,kHome,true,1000);
      check(!close(s,kSideApp,kNav,false,true,false).backToPhone,"iDrive moved to another application: no return"); }
    { State s;   // parking screen over the side camera (reverse)
      open(s,kSideApp,kHome,true,1000);
      check(!open(s,kPdcApp,kHome,false,2000),"parking screen over side view: no camera flag of its own");
      check(owns(s,kHome,false),"parking screen over side view: the return is kept");
      check(close(s,kSideApp,kPdcApp,false,true,false).backToPhone,"side closed under the parking screen: still ours"); }
    { State s;   // night vision
      open(s,kNightApp,kHome,true,1000);
      check(activeAppFor(s,kHome,false)==kHome,"night vision: getActiveApplication untouched");
      check(close(s,kNightApp,kHome,false,true,false).backToPhone,"night vision closes back to CarPlay"); }
    { State s;   // side view twice in quick succession
      open(s,kSideApp,kHome,true,1000); close(s,kSideApp,kHome,false,true,false);
      open(s,kSideApp,kHome,true,1200);
      check(s.owner&&s.openedMs==1200,"quick second round starts fresh");
      open(s,kSideApp,kHome,false,1300);
      check(s.owner&&s.openedMs==1200,"a repeated open does not lose the return"); }
    { State s;   // stock closes a second time while our page is back
      Close c=close(s,kSideApp,kHome,true,false,false);
      check(!c.callStock&&!c.backToPhone,"second close with our page on screen is swallowed (stock would open MEDIA)"); }
    { State s;   // focus clears a camera screen that got no close, but not too early
      open(s,kSideApp,kHome,true,1000);
      check(!pageFocused(s,1000+kFocusMinMs-1),"late focus event during the first moments is ignored");
      check(pageFocused(s,1000+kFocusMinMs),"our focus later clears the camera screen");
      check(!pageFocused(s,9000),"nothing to clear twice"); }
    { State s;
      check(!blocksOurRequests(s,false),"no camera: our requests run");
      open(s,kSideApp,kHome,true,1000);
      check(blocksOurRequests(s,false),"camera up: no focus request / MENU of ours");
      check(!blocksOurRequests(s,true),"the driver's own key lifts the block"); }
    { State s;
      check(!open(s,1,kHome,true,1),"other macro applications are not cameras");
      Close c=close(s,kPdcApp,kPdcApp,false,false,false);
      check(c.callStock&&!c.cameraOff&&!c.backToPhone,"parking close is left to the existing code"); }
    printf("%d checks, %d failed\n",g_checks,g_fail);
    return g_fail?1:0;
}
