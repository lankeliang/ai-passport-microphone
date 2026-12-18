#ifndef AI_PASSPORT_AUDIO_SINK_H
#define AI_PASSPORT_AUDIO_SINK_H

#include <CoreAudio/CoreAudio.h>
#include <stdint.h>

#include "audio_ring.h"

#define AUDIO_SINK_ERROR (-1)
#define AUDIO_SINK_OK 0
#define AUDIO_SINK_NOT_FOUND 1

typedef struct {
    AudioObjectID device_id;
    AudioDeviceIOProcID io_proc_id;
    audio_ring_t *ring;
    char uid[256];
} audio_sink_t;

/* Returns 1 when found, 0 when absent, or -1 on a CoreAudio error. */
int audio_sink_find_by_uid(const char *uid, AudioObjectID *device_id);

int audio_sink_start(audio_sink_t *sink, const char *uid, audio_ring_t *ring);
void audio_sink_stop(audio_sink_t *sink);

/* Confirm that the object ID still names the same UID and is alive. */
int audio_sink_is_alive(const audio_sink_t *sink);

#endif
