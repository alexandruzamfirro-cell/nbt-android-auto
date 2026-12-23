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
    i = in(1025, 1, 0, 0, 0); check(!sv_accept(&g, &i, 1), "while held: pictures dropped");
    i = in(1040, 1, 0, 0, 0); check(sv_step(&g, &i) == SV_HOLD, "held while the camera is on (no second drop)");
    i = in(1060, 1, 1, 0, 0); check(sv_step(&g, &i) == SV_HOLD, "page visible but camera flag still there: held");
    i = in(5000, 0, 0, 0, 0); check(sv_step(&g, &i) == SV_HOLD, "camera off, page not on screen: held");
    i = in(5100, 0, 1, 0, 0); check(sv_step(&g, &i) == SV_RUN, "camera off and page back: resumes");
    i = in(5110, 0, 1, 0, 0); check(!sv_accept(&g, &i, 0), "after resume a P frame waits for the key frame");
    i = in(5150, 0, 1, 0, 0); check(sv_accept(&g, &i, 1), "the key frame is decoded");
    i = in(5170, 0, 1, 0, 1); check(sv_accept(&g, &i, 0), "then every picture");

    memset(&g, 0, sizeof g);
    i = in(1000, 1, 0, 0, 1); sv_step(&g, &i);
    i = in(2000, 0, 1, 0, 0); sv_step(&g, &i);
    {
        struct sv_in a = in(2000 + SV_IDR_WAIT_MS - 1, 0, 1, 0, 0), b = in(2000 + SV_IDR_WAIT_MS, 0, 1, 0, 0);
        const int early = sv_accept(&g, &a, 0);
        check(!early && sv_accept(&g, &b, 0), "no key frame: decodes anyway after the wait");
    }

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
    i = in(1000, 1, 0, 0, 1); i.pinned = 1; check(sv_step(&g, &i) == SV_DROP, "stability notice running: handed back at the opening all the same");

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

    /* 360 view, then side camera: PDCStatus stays 1 when the page is back */
    memset(&g, 0, sizeof g);
    i = in(1000, 0, 0, 1, 1); sv_step(&g, &i);
    i = in(3000, 1, 0, 1, 1); sv_step(&g, &i);
    i = in(3450, 1, 0, 1, 1); check(sv_step(&g, &i) == SV_DROP, "360 then side camera: handed back in the gap");
    i = in(4000, 0, 1, 1, 0); check(sv_step(&g, &i) == SV_HOLD, "side camera off, page back, PDC still 1: held");
    i = in(9000, 0, 1, 1, 0); check(sv_step(&g, &i) == SV_HOLD && !sv_accept(&g, &i, 1),
                                    "more than 2 s later, PDC still 1: held, a key frame opens no stream");
    i = in(20000, 0, 1, 0, 0); check(sv_step(&g, &i) == SV_RUN && !g.held, "PDCStatus 2: clean restore");
    i = in(20100, 0, 1, 0, 0); check(sv_accept(&g, &i, 1), "the key frame then opens the stream");

    /* the camera's stream ends a little after PDCStatus 2 */
    memset(&g, 0, sizeof g);
    i = in(1000, 1, 0, 0, 1); sv_step(&g, &i);
    i = in(2000, 0, 1, 1, 0); sv_step(&g, &i);
    i = in(2000 + SV_CAMERA_END_MS - 1, 0, 1, 0, 0); check(sv_step(&g, &i) == SV_HOLD, "just after PDC off: still held");
    i = in(2000 + SV_CAMERA_END_MS, 0, 1, 0, 0); check(sv_step(&g, &i) == SV_RUN, "0.7 s after PDC off: resumes");

    /* hand-back done, waiting for a key frame, then a camera comes */
    {
        const struct { int side, live, reverse; const char* what; } cam[] = {
            {0, 1, 1, "reverse"}, {0, 0, 1, "reverse just left (1 s grace)"}, {0, 1, 0, "360 / parking"},
            {1, 0, 0, "side view"}};
        unsigned n;
        for (n = 0; n < sizeof cam / sizeof cam[0]; ++n) {
            memset(&g, 0, sizeof g);
            i = in(1000, 1, 0, 0, 1); sv_step(&g, &i);
            i = in(2000, 0, 1, 0, 0); sv_step(&g, &i);
            i = in(2100, cam[n].side, 0, cam[n].live, 0); i.reverse = cam[n].reverse;
            sv_step(&g, &i);
            {
                const int key = sv_accept(&g, &i, 1), other = sv_accept(&g, &i, 0);
                i = in(30000, cam[n].side, 0, cam[n].live, 0); i.reverse = cam[n].reverse;
                printf("    camera: %s\n", cam[n].what);
                check(!key && !other && !sv_accept(&g, &i, 0), "no stream under it, also after the key frame wait");
            }
            i = in(31000, 0, 1, 0, 0); sv_step(&g, &i);
            i = in(31000 + SV_CAMERA_END_MS, 0, 1, 0, 0); sv_step(&g, &i);
            i = in(31800, 0, 1, 0, 0); check(!sv_accept(&g, &i, 0), "camera gone: a P frame still waits");
            i = in(31900, 0, 1, 0, 0); check(sv_accept(&g, &i, 1), "camera gone: the next key frame opens it");
        }
    }
    memset(&g, 0, sizeof g);   /* a camera between two steps of the read loop */
    i = in(1000, 0, 1, 1, 0); check(!sv_accept(&g, &i, 1), "first stream of the boot: not under a camera");
    memset(&g, 0, sizeof g);
    i = in(1000, 0, 1, 1, 1); check(sv_accept(&g, &i, 0), "an existing stream keeps decoding under a camera");

    /* stability notice running while cameras arrive */
    memset(&g, 0, sizeof g);
    i = in(1000, 1, 0, 0, 1); i.pinned = 1; sv_step(&g, &i);
    check(g.held, "notice + side view: stream gone before the side camera's starts");
    i = in(3000, 1, 0, 0, 0); check(sv_step(&g, &i) == SV_HOLD, "notice over meanwhile: no second, late close");
    i = in(5000, 0, 1, 0, 0); check(sv_step(&g, &i) == SV_RUN, "notice + side view: no permanent hold");

    memset(&g, 0, sizeof g);
    i = in(1000, 1, 0, 1, 1); i.pinned = 1; sv_step(&g, &i);
    i = in(1600, 1, 0, 1, 1); i.pinned = 1; check(sv_step(&g, &i) == SV_RUN, "notice, over a live camera, gap not seen");
    i = in(9000, 1, 0, 1, 1); check(sv_step(&g, &i) == SV_RUN, "notice over: nothing closed over the live side camera");
    i = in(9500, 1, 0, 0, 1); check(sv_step(&g, &i) == SV_RUN, "also not when the other camera ends");
    i = in(12000, 0, 1, 0, 1); check(sv_step(&g, &i) == SV_RUN && !g.held, "cameras off: the kept stream goes on");

    memset(&g, 0, sizeof g);   /* a stream that shows up while the side camera is already on is not closed */
    i = in(1000, 1, 0, 0, 1); sv_step(&g, &i);
    g.held = 0;
    i = in(5000, 1, 0, 0, 1); check(sv_step(&g, &i) == SV_RUN, "no close after the opening without a measured gap");

    memset(&g, 0, sizeof g);
    i = in(1000, 1, 0, 1, 1); i.pinned = 1; sv_step(&g, &i);
    i = in(1450, 1, 0, 1, 1); i.pinned = 1; check(sv_step(&g, &i) == SV_DROP, "notice, over a live camera: the gap is used");

    memset(&g, 0, sizeof g);
    i = in(1000, 0, 0, 0, 1); i.pinned = 1; check(sv_session_end(&g, &i) == 0, "session end during the notice: stream stays");
    memset(&g, 0, sizeof g);
    i = in(1000, 0, 0, 0, 1); i.reverse = 1; check(sv_session_end(&g, &i) == 0, "session end just after reverse: left alone");

    check(sv_has_idr(idr, sizeof idr) && !sv_has_idr(p, sizeof p), "key frame detection");
    printf("%d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
