/* nbt_decoder and the side cameras: when our video stream must be handed back to the window server, and when a new
 * one may be set up. Pure logic (host test test_side_view_gate_host.c). C99, gcc 4.4.
 * Facts it encodes are from PCichowczyc/nbt-aacp (kammelleon-base: docs/DECODER.md "Side cameras", camera_side.c,
 * GPL-3.0), car-tested there on an F11: while a stream of ours exists, even hidden, the side cameras go black; closing
 * it while another camera's stream is live resets the head unit; over a live camera there is a gap 400..550 ms after the
 * side camera opened in which it can go. Added here: a circuit breaker. */
#ifndef SIDE_VIEW_GATE_H
#define SIDE_VIEW_GATE_H

enum { SV_GAP_FROM_MS = 400, SV_GAP_TO_MS = 550, SV_WINDOW_MS = 60000, SV_MAX_DROPS = 5,
       SV_COOLDOWN_MS = 60000, SV_IDR_WAIT_MS = 3000 };

enum sv_action { SV_RUN, SV_DROP, SV_HOLD };

struct sv_in {
    long long now;
    int side;           /* /fs/ram3/nbt-aa-camera exists */
    int page;           /* our page is on screen (no nbt-aa-hidden) */
    int camera_live;    /* gear R or PDCStatus 1: another camera's stream may be running */
    int reverse;        /* gear R (or within 1 s of it) */
    int stream;         /* a stream of ours exists */
    int pinned;         /* the stream must stay (stability notice running) */
};

struct sv_gate {
    int held;                   /* no stream of ours; the phone's pictures are dropped */
    int side;
    long long over_at;          /* side camera came over a live camera, when; 0: it did not */
    long long window_from;
    int drops;
    long long tripped_until;
    long long idr_deadline;     /* after a hold: decode again from a key frame (0: not waiting) */
};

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
    if (in->side && !g->side)
        g->over_at = in->camera_live && in->stream ? in->now : 0;
    g->side = in->side;
    if (!in->side)
        g->over_at = 0;

    if (!g->held) {
        if (!in->side || in->pinned)
            return SV_RUN;
        if (!in->stream) {      /* nothing to hand back, and none is set up now */
            g->held = 1;
            return SV_HOLD;
        }
        if (g->over_at) {
            const long long since = in->now - g->over_at;
            if (since < SV_GAP_FROM_MS || since > SV_GAP_TO_MS || in->reverse)
                return SV_RUN;  /* missed or not safe: keep it, hidden (side picture may stay black) */
        }
        g->held = 1;
        sv_count_drop(g, in->now);
        return SV_DROP;
    }
    if (in->side || !in->page || in->camera_live || in->now < g->tripped_until)
        return SV_HOLD;
    g->held = 0;
    g->idr_deadline = in->now + SV_IDR_WAIT_MS;
    return SV_RUN;
}

/* one access unit: 1 decode it. After a hold the parser is new: start at a key frame, or after SV_IDR_WAIT_MS anyway */
static inline int sv_accept(struct sv_gate* g, long long now, int has_idr)
{
    if (g->held)
        return 0;
    if (!g->idr_deadline)
        return 1;
    if (!has_idr && now < g->idr_deadline)
        return 0;
    g->idr_deadline = 0;
    return 1;
}

/* the phone's session ended: hand the stream back unless that is unsafe */
static inline int sv_session_end(struct sv_gate* g, const struct sv_in* in)
{
    if (g->held || in->side || in->camera_live || in->pinned || !in->stream)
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
