#include "audio_sink.h"

#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <string.h>

static OSStatus audio_sink_io_proc(AudioObjectID inDevice,
                                   const AudioTimeStamp *inNow,
                                   const AudioBufferList *inInputData,
                                   const AudioTimeStamp *inInputTime,
                                   AudioBufferList *outOutputData,
                                   const AudioTimeStamp *inOutputTime,
                                   void *inClientData) {
    (void)inDevice;
    (void)inNow;
    (void)inInputData;
    (void)inInputTime;
    (void)inOutputTime;

    if (outOutputData == NULL) {
        return noErr;
    }

    /*
     * The receiver is a mono float32 stream. Zero every byte first so a
     * missing/underfilled ring can only ever produce silence. This callback
     * performs no allocation, locking, logging, or filesystem access.
     */
    for (UInt32 i = 0; i < outOutputData->mNumberBuffers; ++i) {
        AudioBuffer *buffer = &outOutputData->mBuffers[i];
        if (buffer->mData != NULL && buffer->mDataByteSize != 0) {
            memset(buffer->mData, 0, buffer->mDataByteSize);
        }
    }
    if (outOutputData->mNumberBuffers == 0) {
        return noErr;
    }

    AudioBuffer *first = &outOutputData->mBuffers[0];
    audio_ring_t *ring = (audio_ring_t *)inClientData;
    if (ring != NULL && first->mData != NULL && first->mNumberChannels == 1) {
        UInt32 frame_count = first->mDataByteSize / (UInt32)sizeof(float);
        if (frame_count != 0) {
            audio_ring_read(ring, (float *)first->mData, frame_count,
                            AUDIO_RING_MAX_BACKLOG_FRAMES);
        }
    }
    return noErr;
}

int audio_sink_find_by_uid(const char *uid, AudioObjectID *device_id) {
    if (uid == NULL || uid[0] == '\0' || device_id == NULL) {
        return AUDIO_SINK_ERROR;
    }
    *device_id = kAudioObjectUnknown;

    CFStringRef wanted = CFStringCreateWithCString(kCFAllocatorDefault, uid,
                                                   kCFStringEncodingUTF8);
    if (wanted == NULL) {
        return AUDIO_SINK_ERROR;
    }

    /*
     * A hidden AudioDevice is deliberately absent from
     * kAudioHardwarePropertyDevices. Translate its UID through the system
     * object instead; the qualifier is a CFStringRef and the result is an
     * AudioDeviceID.
     */
    AudioObjectPropertyAddress uid_address = {
        .mSelector = kAudioHardwarePropertyTranslateUIDToDevice,
        .mScope = kAudioObjectPropertyScopeGlobal,
        .mElement = kAudioObjectPropertyElementMain,
    };
    AudioObjectID found = kAudioObjectUnknown;
    UInt32 size = (UInt32)sizeof(found);
    OSStatus status = AudioObjectGetPropertyData(
        kAudioObjectSystemObject, &uid_address,
        (UInt32)sizeof(wanted), &wanted, &size, &found);
    CFRelease(wanted);
    if (status != noErr) {
        return AUDIO_SINK_ERROR;
    }
    if (size != sizeof(found)) {
        return AUDIO_SINK_ERROR;
    }
    if (found == kAudioObjectUnknown) {
        return 0;
    }
    *device_id = found;
    return 1;
}

int audio_sink_start(audio_sink_t *sink, const char *uid, audio_ring_t *ring) {
    if (sink == NULL || uid == NULL || ring == NULL ||
        strlen(uid) >= sizeof(sink->uid)) {
        return AUDIO_SINK_ERROR;
    }
    memset(sink, 0, sizeof(*sink));
    sink->device_id = kAudioObjectUnknown;

    AudioObjectID device_id = kAudioObjectUnknown;
    int found = audio_sink_find_by_uid(uid, &device_id);
    if (found <= 0) {
        return found == 0 ? AUDIO_SINK_NOT_FOUND : AUDIO_SINK_ERROR;
    }

    AudioDeviceIOProcID io_proc_id = NULL;
    OSStatus status =
        AudioDeviceCreateIOProcID(device_id, audio_sink_io_proc, ring, &io_proc_id);
    if (status != noErr) {
        fprintf(stderr, "audio sink: AudioDeviceCreateIOProcID failed (%d)\n",
                (int)status);
        return AUDIO_SINK_ERROR;
    }
    status = AudioDeviceStart(device_id, io_proc_id);
    if (status != noErr) {
        fprintf(stderr, "audio sink: AudioDeviceStart failed (%d)\n", (int)status);
        (void)AudioDeviceDestroyIOProcID(device_id, io_proc_id);
        return AUDIO_SINK_ERROR;
    }

    sink->device_id = device_id;
    sink->io_proc_id = io_proc_id;
    sink->ring = ring;
    memcpy(sink->uid, uid, strlen(uid) + 1);
    return AUDIO_SINK_OK;
}

void audio_sink_stop(audio_sink_t *sink) {
    if (sink == NULL) {
        return;
    }
    if (sink->device_id != kAudioObjectUnknown && sink->io_proc_id != NULL) {
        (void)AudioDeviceStop(sink->device_id, sink->io_proc_id);
        (void)AudioDeviceDestroyIOProcID(sink->device_id, sink->io_proc_id);
    }
    sink->device_id = kAudioObjectUnknown;
    sink->io_proc_id = NULL;
    sink->ring = NULL;
    sink->uid[0] = '\0';
}

int audio_sink_is_alive(const audio_sink_t *sink) {
    if (sink == NULL || sink->device_id == kAudioObjectUnknown ||
        sink->io_proc_id == NULL || sink->uid[0] == '\0') {
        return 0;
    }

    AudioObjectPropertyAddress alive_address = {
        .mSelector = kAudioDevicePropertyDeviceIsAlive,
        .mScope = kAudioObjectPropertyScopeGlobal,
        .mElement = kAudioObjectPropertyElementMain,
    };
    UInt32 alive = 0;
    UInt32 alive_size = (UInt32)sizeof(alive);
    OSStatus status = AudioObjectGetPropertyData(sink->device_id, &alive_address,
                                                 0, NULL, &alive_size, &alive);
    if (status != noErr || alive == 0) {
        return 0;
    }

    AudioObjectID current = kAudioObjectUnknown;
    int found = audio_sink_find_by_uid(sink->uid, &current);
    return found == 1 && current == sink->device_id;
}
