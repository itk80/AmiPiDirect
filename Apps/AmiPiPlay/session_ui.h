/* SPDX-License-Identifier: MPL-2.0 */
#pragma once
/* One decision per pass, even when the window has lost focus. Never let
   an event queued during playback start another session on the way out. */
enum play_action { PLAY_WAIT, PLAY_STORE, PLAY_DETACH };
static enum play_action play_poll(unsigned phase, unsigned id, unsigned owner)
{
    if (phase == W4_FREE || !owner || id != owner) return PLAY_DETACH;
    return phase == W4_DRAIN ? PLAY_STORE : PLAY_WAIT;
}
static int play_can_start(int busy_at_entry, int busy_now, int closing, int repeat)
{
    return !busy_at_entry && !busy_now && !closing && !repeat;
}
/* Monitor 62 keeps the previous GL exit code and run count even when idle. */
static int play_mesa_busy(unsigned status)
{
    return (status & 0xff000000u) == 0x47000000u && (status & 6u);
}
