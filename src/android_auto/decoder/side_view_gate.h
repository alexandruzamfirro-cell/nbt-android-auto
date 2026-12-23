/* nbt_decoder and the side cameras: when our video stream must be handed back to the window server, and when a new
 * one may be set up. Pure logic (host test test_side_view_gate_host.c). C99, gcc 4.4.
 * Facts it encodes are from PCichowczyc/nbt-aacp (kammelleon-base: docs/DECODER.md "Side cameras", camera_side.c,
 * GPL-3.0), car-tested there on an F11: while a stream of ours exists, even hidden, the side cameras go black; closing
 * it while another camera's stream is live resets the head unit; over a live camera there is a gap 400..550 ms after the
 * side camera opened in which it can go. A hand-back happens at the opening or in that gap, never later, so nothing
 * postpones it, the stability notice included. Added here: a circuit breaker. */
#ifndef SIDE_VIEW_GATE_H
#define SIDE_VIEW_GATE_H

enum { SV_GAP_FROM_MS = 400, SV_GAP_TO_MS = 550, SV_WINDOW_MS = 60000, SV_MAX_DROPS = 5,
       SV_COOLDOWN_MS = 60000, SV_IDR_WAIT_MS = 3000,
       SV_CAMERA_END_MS = 700 };   /* the camera's stream may outlive gear R / PDCStatus 1 a little */

enum sv_action { SV_RUN, SV_DROP, SV_HOLD };

struct sv_in {
    long long now;
    int side;           /* /fs/ram3/nbt-aa-camera exists */
    int page;           /* our page is on screen (no nbt-aa-hidden) */
    int camera_live;    /* gear R or PDCStatus 1: another camera's stream may be running */
    int reverse;        /* gear R (or within 1 s of it) */
    int stream;         /* a stream of ours exists */
    int pinned;         /* stability notice running: keep the stream at the session's end */
};

struct sv_gate {
    int held;                   /* no stream of ours; the phone's pictures are dropped */
    int side;
    long long over_at;          /* side camera came over a live camera, when; 0: it did not */
    long long window_from;
    int drops;
    long long tripped_until;
    long long idr_deadline;     /* after a hold: decode again from a key frame (0: not waiting) */
    long long camera_until;     /* gear R / PDCStatus 1 last seen + SV_CAMERA_END_MS */
    int wait_key;               /* pictures were dropped under a camera: wait for a key frame once it is gone */
};

/* reverse or the parking assistant's camera is on, or has only just ended */
static inline int sv_camera_on(struct sv_gate* g, const struct sv_in* in)
{
    if (in->camera_live || in->reverse)
        g->camera_until = in->now + SV_CAMERA_END_MS;
    return in->now < g->camera_until;
}

static inline void sv_count_drop(struct sv_gate* g, long long now)
{
    if (!g->drops || now - g->window_from > SV_WINDOW_MS) {
        g->window_from = now;
        g->drops = 0;
    }
    if (++g->drops > SV_MAX_DROPS)
        g->tripped_until = now + SV_COOLDOWN_MS;
}

/* called every turn of the read loop (at least every 20 ms) */
static inline enum sv_action sv_step(struct sv_gate* g, const struct sv_in* in)
{
    const int camera = sv_camera_on(g, in);
    const int opening = in->side && !g->side;

    if (opening)
        g->over_at = camera && in->stream ? in->now : 0;
    g->side = in->side;
    if (!in->side)
        g->over_at = 0;

    if (!g->held) {
        if (!in->side)
            return SV_RUN;
        if (!in->stream) {      /* nothing to hand back, and none is set up now */
            g->held = 1;
            return SV_HOLD;
        }
        if (!opening && !g->over_at)
            return SV_RUN;      /* late: the side camera's stream may be live by now */
        if (g->over_at) {
            const long long since = in->now - g->over_at;
            if (since < SV_GAP_FROM_MS || since > SV_GAP_TO_MS || in->reverse)
                return SV_RUN;  /* missed or not safe: keep it, hidden (side picture may stay black) */
        }
        g->held = 1;
        sv_count_drop(g, in->now);
        return SV_DROP;
    }
    if (in->side || !in->page || camera || in->now < g->tripped_until)
        return SV_HOLD;
    g->held = 0;
    g->idr_deadline = in->now + SV_IDR_WAIT_MS;
    return SV_RUN;
}

/* one access unit: 1 decode it. No stream is set up while a camera is on or coming. After a hold, or after pictures
 * dropped here, the parser is new: start at a key frame, or after SV_IDR_WAIT_MS anyway */
static inline int sv_accept(struct sv_gate* g, const struct sv_in* in, int has_idr)
{
    const int camera = sv_camera_on(g, in);

    if (g->held)
        return 0;
    if (!in->stream && (in->side || camera)) {
        g->wait_key = 1;
        g->idr_deadline = 0;
        return 0;
    }
    if (g->wait_key) {
        g->wait_key = 0;
        g->idr_deadline = in->now + SV_IDR_WAIT_MS;
    }
    if (!g->idr_deadline)
        return 1;
    if (!has_idr && in->now < g->idr_deadline)
        return 0;
    g->idr_deadline = 0;
    return 1;
}

/* the phone's session ended: hand the stream back unless that is unsafe */
static inline int sv_session_end(struct sv_gate* g, const struct sv_in* in)
{
    const int camera = sv_camera_on(g, in);

    if (g->held || in->side || camera || in->pinned || !in->stream)
        return 0;
    g->held = 1;
    return 1;
}

/* does an Annex B access unit hold an IDR slice (NAL type 5) */
static inline int sv_has_idr(const unsigned char* d, unsigned long n)
{
    unsigned long i;
    for (i = 0; i + 3 < n; ++i)
        if (!d[i] && !d[i + 1] && d[i + 2] == 1 && (d[i + 3] & 0x1f) == 5)
            return 1;
    return 0;
}

#endif
