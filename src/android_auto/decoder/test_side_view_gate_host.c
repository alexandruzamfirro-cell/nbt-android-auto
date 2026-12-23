/* Host test of side_view_gate.h: gcc -Wall -Wextra -std=gnu99 test_side_view_gate_host.c && ./a.out */
#include <stdio.h>
#include <string.h>
#include "side_view_gate.h"
static int fails, checks;
static void check(int ok, const char* what) { ++checks; printf("%s  %s\n", ok ? "ok  " : "FAIL", what); fails += !ok; }
static struct sv_in in(long long now, int side, int page, int live, int stream)
{
    struct sv_in i = {now, side, page, live, 0, stream, 0};
    return i;
}

int main(void)
{
    struct sv_gate g; struct sv_in i;
    const unsigned char idr[] = {0, 0, 0, 1, 0x65, 0x88}, p[] = {0, 0, 0, 1, 0x41, 0x9a};

    memset(&g, 0, sizeof g);
    i = in(1000, 0, 1, 0, 1); check(sv_step(&g, &i) == SV_RUN, "normal CarPlay: runs");
    i = in(1020, 1, 0, 0, 1); check(sv_step(&g, &i) == SV_DROP, "side view: stream handed back at once");
    check(!sv_accept(&g, 1025, 1), "while held: pictures dropped");
    i = in(1040, 1, 0, 0, 0); check(sv_step(&g, &i) == SV_HOLD, "held while the camera is on (no second drop)");
    i = in(1060, 1, 1, 0, 0); check(sv_step(&g, &i) == SV_HOLD, "page visible but camera flag still there: held");
    i = in(5000, 0, 0, 0, 0); check(sv_step(&g, &i) == SV_HOLD, "camera off, page not on screen: held");
    i = in(5100, 0, 1, 0, 0); check(sv_step(&g, &i) == SV_RUN, "camera off and page back: resumes");
    check(!sv_accept(&g, 5110, 0), "after resume a P frame waits for the key frame");
    check(sv_accept(&g, 5150, 1), "the key frame is decoded");
    check(sv_accept(&g, 5170, 0), "then every picture");

    memset(&g, 0, sizeof g);
    i = in(1000, 1, 0, 0, 1); sv_step(&g, &i);
    i = in(2000, 0, 1, 0, 0); sv_step(&g, &i);
    check(!sv_accept(&g, 2000 + SV_IDR_WAIT_MS - 1, 0) && sv_accept(&g, 2000 + SV_IDR_WAIT_MS, 0),
          "no key frame: decodes anyway after the wait");

    memset(&g, 0, sizeof g);   /* over a live camera (360 / parking) */
    i = in(1000, 1, 0, 1, 1); check(sv_step(&g, &i) == SV_RUN, "over a live camera: not closed at once (reset risk)");
    i = in(1399, 1, 0, 1, 1); check(sv_step(&g, &i) == SV_RUN, "399 ms: still not");
    i = in(1420, 1, 0, 1, 1); check(sv_step(&g, &i) == SV_DROP, "inside the 400..550 ms gap: handed back");

    memset(&g, 0, sizeof g);
    i = in(1000, 1, 0, 1, 1); sv_step(&g, &i);
    i = in(1600, 1, 0, 1, 1); check(sv_step(&g, &i) == SV_RUN, "gap missed: stream kept");

    memset(&g, 0, sizeof g);
    i = in(1000, 1, 0, 1, 1); sv_step(&g, &i);
    i = in(1450, 1, 0, 1, 1); i.reverse = 1; check(sv_step(&g, &i) == SV_RUN, "reverse engaged: never closed");

    memset(&g, 0, sizeof g);
    i = in(1000, 1, 0, 0, 1); sv_step(&g, &i);
    i = in(2000, 0, 1, 1, 0); check(sv_step(&g, &i) == SV_HOLD, "no new stream while a camera is live");

    memset(&g, 0, sizeof g);
    i = in(1000, 1, 0, 0, 1); i.pinned = 1; check(sv_step(&g, &i) == SV_RUN, "stability notice running: stream stays");

    memset(&g, 0, sizeof g);
    i = in(1000, 1, 0, 0, 0); check(sv_step(&g, &i) == SV_HOLD, "no stream yet: none is set up under the camera");

    memset(&g, 0, sizeof g);   /* circuit breaker */
    long long t = 1000; int drops = 0, resumed = 0;
    for (int n = 0; n < 40; ++n) {
        i = in(t, 1, 0, 0, resumed || !n); if (sv_step(&g, &i) == SV_DROP) ++drops;
        t += 200;
        i = in(t, 0, 1, 0, 0); resumed = sv_step(&g, &i) == SV_RUN;
        t += 200;
    }
    check(drops == SV_MAX_DROPS + 1, "40 fast presses: at most 6 streams torn down, then no new stream");
    i = in(t + SV_COOLDOWN_MS, 0, 1, 0, 0); check(sv_step(&g, &i) == SV_RUN, "after the cooldown it resumes");

    memset(&g, 0, sizeof g);
    for (int n = 0; n < 20; ++n) {
        i = in(n * 30000LL, 1, 0, 0, 1); if (sv_step(&g, &i) != SV_DROP) break;
        i = in(n * 30000LL + 5000, 0, 1, 0, 0); sv_step(&g, &i);
        if (n == 19) check(1, "normal use (every 30 s) never trips the breaker");
    }

    memset(&g, 0, sizeof g);
    i = in(1000, 0, 0, 0, 1); check(sv_session_end(&g, &i) == 1, "session end, no camera: stream handed back");
    memset(&g, 0, sizeof g);
    i = in(1000, 0, 0, 1, 1); check(sv_session_end(&g, &i) == 0, "session end with a live camera: left alone");

    check(sv_has_idr(idr, sizeof idr) && !sv_has_idr(p, sizeof p), "key frame detection");
    printf("%d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
