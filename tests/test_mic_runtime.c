#include "mic_runtime.h"

#include <assert.h>
#include <stdio.h>

int main(void) {
    mic_runtime_snapshot_t snap;
    mic_runtime_init();
    mic_runtime_snapshot(&snap);
    assert(!snap.muted);
    assert(snap.link == MIC_LINK_WAITING);
    assert(snap.level_permille == 0);
    assert(snap.battery_soc == -1);
    assert(snap.frames_sent == 0);
    assert(snap.overruns == 0);
    assert(!mic_runtime_take_siri_request());

    mic_runtime_request_siri();
    assert(mic_runtime_take_siri_request());
    assert(!mic_runtime_take_siri_request());

    mic_runtime_toggle_mute();
    assert(mic_runtime_muted());
    mic_runtime_toggle_mute();
    assert(!mic_runtime_muted());

    mic_runtime_set_link_state(MIC_LINK_STREAMING);
    assert(mic_runtime_link_state() == MIC_LINK_STREAMING);
    mic_runtime_set_level(1200);
    mic_runtime_set_battery_soc(101);
    mic_runtime_note_frame_sent();
    mic_runtime_note_frame_sent();
    mic_runtime_note_overrun();
    mic_runtime_snapshot(&snap);
    assert(snap.link == MIC_LINK_STREAMING);
    assert(snap.level_permille == 1000);
    assert(snap.battery_soc == -1);
    assert(snap.frames_sent == 2);
    assert(snap.overruns == 1);

    mic_runtime_set_battery_soc(73);
    mic_runtime_set_link_state(MIC_LINK_ERROR);
    mic_runtime_snapshot(&snap);
    assert(snap.battery_soc == 73);
    assert(snap.link == MIC_LINK_ERROR);

    puts("mic runtime tests passed");
    return 0;
}
