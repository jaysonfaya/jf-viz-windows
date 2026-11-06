/* JF VIZ Desktop (JJ DA PLUG): the pad bus. JF VIZ PADS (an instrument: MPC 2 only sends MIDI to instruments) writes note
 * on/off into a small ring in shared memory; every JF VIZ reads it. Shared memory because the two plug-ins are two DLLs (no
 * shared statics); it also reaches a JF VIZ in another program. Lock-free; if shared memory is not allowed (sandbox), the ring
 * lives in this module only. MIT. */
#pragma once
#include <cstdint>

namespace jv
{
struct PadNote { int ch, note; float vel; };

namespace padbus
{
    void send (int channel, int note, float vel);   // any thread, never blocks
    /* a reader: starts at "now" (old notes are not replayed) */
    struct Reader
    {
        uint64_t pos = 0;
        bool started = false;
        int read (PadNote* out, int max);           // returns how many
    };
    bool shared();                                  // true if the ring is in shared memory
}
} // namespace jv
