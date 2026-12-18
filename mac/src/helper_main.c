#define _DARWIN_C_SOURCE 1

#include "audio_ring.h"
#include "audio_sink.h"
#include "mic_receiver.h"
#include "mic_protocol.h"
#include "mic_stream.h"
#include "pcm_resampler.h"
#include "serial_port.h"

#include <errno.h>
#include <limits.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define HELPER_DEFAULT_UID "com.aipassport.microphone.receiver"
#define HELPER_PROBE_TIMEOUT_MS 3000
#define HELPER_START_TIMEOUT_MS 3000
#define HELPER_RECONNECT_DELAY_MS 500
#define HELPER_HEALTH_INTERVAL_MS 1000
#define HELPER_STATS_INTERVAL_MS 5000
#define HELPER_POLL_SLICE_MS 100
#define HELPER_STREAM_IDLE_TIMEOUT_MS 3000

typedef struct {
    bool once;
    bool verbose;
    const char *port_path;
    const char *sink_uid;
} helper_options_t;

static volatile sig_atomic_t g_stop_requested = 0;

static void helper_signal_handler(int signal_number) {
    (void)signal_number;
    g_stop_requested = 1;
}

static uint64_t helper_now_ms(void) {
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) {
        return 0;
    }
    return (uint64_t)now.tv_sec * 1000u + (uint64_t)now.tv_nsec / 1000000u;
}

static int helper_time_left_ms(uint64_t now, uint64_t deadline) {
    if (now >= deadline) {
        return 0;
    }
    uint64_t remaining = deadline - now;
    return remaining > (uint64_t)INT_MAX ? INT_MAX : (int)remaining;
}

static void helper_sleep_interruptible(unsigned milliseconds) {
    uint64_t deadline = helper_now_ms() + milliseconds;
    while (!g_stop_requested) {
        uint64_t now = helper_now_ms();
        if (now >= deadline) {
            break;
        }
        uint64_t remaining = deadline - now;
        struct timespec request;
        request.tv_sec = (time_t)(remaining / 1000u);
        request.tv_nsec = (long)(remaining % 1000u) * 1000000L;
        if (nanosleep(&request, NULL) == 0) {
            break;
        }
        if (errno != EINTR) {
            break;
        }
    }
}

static void helper_print_usage(FILE *stream) {
    fprintf(stream,
            "Usage: ai-passport-mic-helper [--port PATH] [--uid UID] [--once] [--verbose]\n"
            "\n"
            "Receives the AI Passport microphone protocol over USB CDC, resamples\n"
            "16 kHz mono int16 PCM to 48 kHz mono float32, and feeds the hidden\n"
            "AI Passport audio sink.\n"
            "Never changes default audio devices and never writes audio data to disk.\n"
            "\n"
            "  --port PATH   Use this serial device (default: first /dev/cu.usbmodem*\n"
            "                or /dev/cu.usbserial* candidate, retrying until found)\n"
            "  --uid UID     Hidden sink AudioDevice UID\n"
            "                (default: %s)\n"
            "  --once        Exit after one connection session (USB: exits 0 also if no port)\n"
            "  --verbose     Print bounded connection and five-second statistics\n"
            "  --help        Show this help\n",
            HELPER_DEFAULT_UID);
}

typedef struct {
    bool verbose;
    int mismatches;
} info_probe_context_t;

static int helper_info_frame_callback(const mic_protocol_frame_t *frame,
                                      const uint8_t *payload, void *context) {
    info_probe_context_t *probe = (info_probe_context_t *)context;
    if (frame->type != MIC_PROTOCOL_TYPE_INFO) {
        return 0;
    }
    if (mic_receiver_info_matches(payload, frame->payload_len)) {
        return 1;
    }
    if (probe->mismatches == 0 && probe->verbose) {
        fprintf(stderr,
                "probe: INFO did not advertise protocol=ai-passport-mic/1, "
                "sample_rate=16000, channels=1, bits=16\n");
    }
    ++probe->mismatches;
    return 0;
}

static int helper_wait_for_info(serial_port_t *port, bool verbose) {
    serial_flush_input(port);
    if (serial_write_all(port, "HELLO\n", 6, 1000, &g_stop_requested) != 0) {
        return -1;
    }

    mic_stream_t stream;
    mic_stream_init(&stream);
    info_probe_context_t probe = { .verbose = verbose, .mismatches = 0 };
    uint64_t deadline = helper_now_ms() + HELPER_PROBE_TIMEOUT_MS;
    uint8_t received[1024];

    while (!g_stop_requested) {
        uint64_t now = helper_now_ms();
        int remaining = helper_time_left_ms(now, deadline);
        if (remaining == 0) {
            errno = ETIMEDOUT;
            return -1;
        }
        int timeout = remaining < HELPER_POLL_SLICE_MS ? remaining : HELPER_POLL_SLICE_MS;
        ssize_t count = serial_read_some(port, received, sizeof(received), timeout,
                                         &g_stop_requested);
        if (count < 0) {
            return -1;
        }
        if (count == 0) {
            continue;
        }

        int action = mic_stream_feed(&stream, received, (size_t)count,
                                     helper_info_frame_callback, &probe);
        if (action == 1) {
            return 0;
        }
        if (action < 0) {
            errno = EPROTO;
            return -1;
        }
    }
    errno = EINTR;
    return -1;
}

static int helper_pong_frame_callback(const mic_protocol_frame_t *frame,
                                      const uint8_t *payload, void *context) {
    (void)context;
    if (mic_receiver_is_pong(frame, payload)) {
        return 1;
    }
    return 0;
}

/*
 * START and PING are ordered commands on the same stream. Discard every audio
 * frame that arrives before the STATUS pong, then drop already-buffered input.
 * Consequently no frame received before (or during) reconnect can reach the
 * resampler after this barrier returns.
 */
static int helper_begin_stream(serial_port_t *port) {
    if (serial_flush_input(port) != 0) {
        return -1;
    }
    if (serial_write_all(port, "START\n", 6, 1000, &g_stop_requested) != 0 ||
        serial_write_all(port, "PING\n", 5, 1000, &g_stop_requested) != 0) {
        return -1;
    }

    mic_stream_t stream;
    mic_stream_init(&stream);
    uint64_t deadline = helper_now_ms() + HELPER_START_TIMEOUT_MS;
    uint8_t received[1024];

    while (!g_stop_requested) {
        uint64_t now = helper_now_ms();
        int remaining = helper_time_left_ms(now, deadline);
        if (remaining == 0) {
            errno = ETIMEDOUT;
            return -1;
        }
        int timeout = remaining < HELPER_POLL_SLICE_MS ? remaining : HELPER_POLL_SLICE_MS;
        ssize_t count = serial_read_some(port, received, sizeof(received), timeout,
                                         &g_stop_requested);
        if (count < 0) {
            return -1;
        }
        if (count == 0) {
            continue;
        }

        int action = mic_stream_feed(&stream, received, (size_t)count,
                                     helper_pong_frame_callback, NULL);
        if (action == 1) {
            if (serial_flush_input(port) != 0) {
                return -1;
            }
            return 0;
        }
        if (action < 0) {
            errno = EPROTO;
            return -1;
        }
    }
    errno = EINTR;
    return -1;
}

typedef enum {
    SESSION_RESULT_DISCONNECTED = 0,
    SESSION_RESULT_STOPPED = 1,
    SESSION_RESULT_AUDIO_LOST = 2,
    SESSION_RESULT_ERROR = 3,
} session_result_t;

static int helper_spawn_and_wait(char *const argv[]) {
    pid_t pid = fork();
    if (pid < 0) {
        return -1;
    }
    if (pid == 0) {
        execv("/usr/bin/open", argv);
        _exit(127);
    }
    int status = 0;
    while (waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR) {
            return -1;
        }
    }
    return WIFEXITED(status) && WEXITSTATUS(status) == 0 ? 0 : -1;
}

static int helper_launch_siri(void) {
    // com.apple.Siri is the "Hey Siri" voice-assistant interface. On a
    // mainland-China macOS 27.3 setup it is also the Apple Intelligence Siri
    // surface. Do not prefer the separate next-generation Siri AI app here:
    // it is unavailable in that region.
    char *classic[] = {"/usr/bin/open", "-b", "com.apple.Siri", NULL};
    if (helper_spawn_and_wait(classic) == 0) {
        return 0;
    }

    char *core_services[] = {
        "/usr/bin/open", "-a", "/System/Library/CoreServices/Siri.app", NULL};
    if (helper_spawn_and_wait(core_services) == 0) {
        return 0;
    }

    char *by_name[] = {"/usr/bin/open", "-a", "Siri", NULL};
    return helper_spawn_and_wait(by_name);
}

typedef struct {
    mic_receiver_t *receiver;
    bool verbose;
} session_frame_context_t;

static int helper_session_frame_callback(const mic_protocol_frame_t *frame,
                                         const uint8_t *payload, void *context) {
    session_frame_context_t *session = (session_frame_context_t *)context;
    if (frame->type == MIC_PROTOCOL_TYPE_STATUS &&
        mic_receiver_payload_has_line(payload, frame->payload_len, "event=siri")) {
        if (session->verbose) {
            fprintf(stderr, "Siri requested by long-press OK\n");
        }
        if (helper_launch_siri() != 0 && session->verbose) {
            fprintf(stderr, "Could not open the Siri application\n");
        }
        return 0;
    }
    mic_receiver_process_frame(session->receiver, frame, payload);
    return 0;
}

static session_result_t helper_run_session(serial_port_t *port, audio_ring_t *ring,
                                           pcm_resampler_t *resampler,
                                           const audio_sink_t *sink, bool verbose) {
    mic_stream_t stream;
    mic_stream_init(&stream);
    mic_receiver_t receiver;
    mic_receiver_init(&receiver, ring, resampler);
    session_frame_context_t frame_context = {
        .receiver = &receiver,
        .verbose = verbose,
    };

    uint64_t next_health = helper_now_ms() + HELPER_HEALTH_INTERVAL_MS;
    uint64_t next_stats = helper_now_ms() + HELPER_STATS_INTERVAL_MS;
    uint64_t last_audio_ms = helper_now_ms();
    uint64_t last_audio_frames = receiver.audio_frames;
    uint8_t received[4096];

    while (!g_stop_requested) {
        uint64_t now = helper_now_ms();
        if (now >= next_health) {
            if (!audio_sink_is_alive(sink)) {
                if (verbose) {
                    fprintf(stderr, "audio sink disappeared; reconnecting\n");
                    mic_receiver_print_stats(&receiver, stream.discarded_bytes, ring);
                }
                return SESSION_RESULT_AUDIO_LOST;
            }
            next_health = now + HELPER_HEALTH_INTERVAL_MS;
        }
        if (receiver.audio_frames != last_audio_frames) {
            last_audio_frames = receiver.audio_frames;
            last_audio_ms = now;
        } else if (now - last_audio_ms >= HELPER_STREAM_IDLE_TIMEOUT_MS) {
            // A quiet USB session may be a reboot or a stalled device stream.
            // Reconnect so INFO is revalidated and START is sent again.
            if (verbose) {
                fprintf(stderr, "audio stream idle; reconnecting\n");
                mic_receiver_print_stats(&receiver, stream.discarded_bytes, ring);
            }
            return SESSION_RESULT_DISCONNECTED;
        }
        if (verbose && now >= next_stats) {
            mic_receiver_print_stats(&receiver, stream.discarded_bytes, ring);
            next_stats = now + HELPER_STATS_INTERVAL_MS;
        }

        ssize_t count = serial_read_some(port, received, sizeof(received),
                                         HELPER_POLL_SLICE_MS, &g_stop_requested);
        if (count < 0) {
            if (verbose) {
                fprintf(stderr, "serial: read ended: %s\n", strerror(errno));
                mic_receiver_print_stats(&receiver, stream.discarded_bytes, ring);
            }
            return SESSION_RESULT_DISCONNECTED;
        }
        if (count == 0) {
            continue;
        }

        int action = mic_stream_feed(&stream, received, (size_t)count,
                                     helper_session_frame_callback, &frame_context);
        if (action < 0) {
            if (verbose) {
                mic_receiver_print_stats(&receiver, stream.discarded_bytes, ring);
            }
            return SESSION_RESULT_ERROR;
        }
    }

    if (verbose) {
        mic_receiver_print_stats(&receiver, stream.discarded_bytes, ring);
    }
    return SESSION_RESULT_STOPPED;
}

static int helper_find_serial_candidates(const helper_options_t *options,
                                         serial_candidates_t *candidates) {
    memset(candidates, 0, sizeof(*candidates));
    if (options->port_path != NULL) {
        size_t length = strlen(options->port_path);
        if (length == 0 || length >= PATH_MAX) {
            errno = EINVAL;
            return -1;
        }
        if (access(options->port_path, F_OK) != 0) {
            return 0;
        }
        memcpy(candidates->paths[0], options->port_path, length + 1);
        candidates->count = 1;
        return 1;
    }
    serial_discover(candidates);
    return candidates->count != 0 ? 1 : 0;
}

static int helper_parse_options(int argc, char **argv, helper_options_t *options) {
    memset(options, 0, sizeof(*options));
    options->sink_uid = HELPER_DEFAULT_UID;

    for (int i = 1; i < argc; ++i) {
        const char *argument = argv[i];
        if (strcmp(argument, "--help") == 0) {
            helper_print_usage(stdout);
            return 1;
        }
        if (strcmp(argument, "--once") == 0) {
            options->once = true;
            continue;
        }
        if (strcmp(argument, "--verbose") == 0) {
            options->verbose = true;
            continue;
        }
        if (strcmp(argument, "--port") == 0 || strcmp(argument, "--uid") == 0) {
            if (i + 1 >= argc || argv[i + 1][0] == '\0') {
                fprintf(stderr, "%s requires a non-empty value\n", argument);
                return -1;
            }
            if (strcmp(argument, "--port") == 0) {
                options->port_path = argv[++i];
            } else {
                options->sink_uid = argv[++i];
            }
            continue;
        }
        fprintf(stderr, "Unknown argument: %s\n", argument);
        helper_print_usage(stderr);
        return -1;
    }
    return 0;
}

static int helper_send_stop_best_effort(serial_port_t *port) {
    if (port->fd < 0) {
        return -1;
    }
    return serial_write_all(port, "STOP\n", 5, 250, NULL);
}

int main(int argc, char **argv) {
    helper_options_t options;
    int parse_result = helper_parse_options(argc, argv, &options);
    if (parse_result != 0) {
        return parse_result > 0 ? 0 : 2;
    }

    struct sigaction action;
    memset(&action, 0, sizeof(action));
    action.sa_handler = helper_signal_handler;
    sigemptyset(&action.sa_mask);
    if (sigaction(SIGINT, &action, NULL) != 0 ||
        sigaction(SIGTERM, &action, NULL) != 0) {
        perror("sigaction");
        return 1;
    }
    signal(SIGPIPE, SIG_IGN);

    audio_ring_t ring;
    audio_ring_init(&ring);
    audio_ring_set_prefill(&ring, AUDIO_RING_PREFILL_FRAMES);
    pcm_resampler_t resampler;
    pcm_resampler_reset(&resampler);

    audio_sink_t sink;
    memset(&sink, 0, sizeof(sink));
    sink.device_id = kAudioObjectUnknown;
    bool sink_running = false;
    bool waiting_for_serial_logged = false;
    bool waiting_for_sink_logged = false;
    size_t next_candidate_index = 0;
    int exit_code = 0;

    while (!g_stop_requested) {
        serial_candidates_t candidates;
        int candidate_result = helper_find_serial_candidates(&options, &candidates);
        if (candidate_result < 0) {
            fprintf(stderr, "Invalid --port path\n");
            exit_code = 2;
            break;
        }
        bool has_serial_candidate = candidate_result != 0;
        if (!has_serial_candidate && options.once) {
            fprintf(stderr, "No USB CDC serial port is present; exiting after one attempt.\n");
            break;
        }

        if (!sink_running) {
            int sink_result = audio_sink_start(&sink, options.sink_uid, &ring);
            if (sink_result != AUDIO_SINK_OK) {
                if (options.once) {
                    if (sink_result == AUDIO_SINK_NOT_FOUND) {
                        fprintf(stderr,
                                "Hidden audio sink \"%s\" was not found. "
                                "Is the AI Passport Microphone driver installed and coreaudiod restarted?\n",
                                options.sink_uid);
                    } else {
                        fprintf(stderr, "Could not start the hidden audio sink \"%s\"\n",
                                options.sink_uid);
                    }
                    exit_code = 1;
                    break;
                }
                if (!waiting_for_sink_logged) {
                    fprintf(stderr,
                            "Waiting for hidden audio sink \"%s\" "
                            "(install the driver and restart coreaudiod)\n",
                            options.sink_uid);
                    waiting_for_sink_logged = true;
                }
                helper_sleep_interruptible(1000);
                continue;
            }
            sink_running = true;
            waiting_for_sink_logged = false;
            if (options.verbose) {
                fprintf(stderr, "audio sink ready: %s (device %u)\n",
                        options.sink_uid, (unsigned)sink.device_id);
            }
        }
        if (!has_serial_candidate) {
            if (!waiting_for_serial_logged) {
                if (options.port_path != NULL) {
                    fprintf(stderr, "Waiting for serial port %s\n", options.port_path);
                } else {
                    fprintf(stderr,
                            "Waiting for /dev/cu.usbmodem* or /dev/cu.usbserial*\n");
                }
                waiting_for_serial_logged = true;
            }
            helper_sleep_interruptible(HELPER_RECONNECT_DELAY_MS);
            continue;
        }
        waiting_for_serial_logged = false;

        serial_port_t port = { .fd = -1 };
        char selected_path[PATH_MAX] = "";
        int last_open_errno = 0;
        size_t chosen_index = 0;
        for (size_t attempt = 0; attempt < candidates.count; ++attempt) {
            size_t i = (next_candidate_index + attempt) % candidates.count;
            if (serial_open(candidates.paths[i], &port) == 0) {
                chosen_index = i;
                memcpy(selected_path, candidates.paths[i], strlen(candidates.paths[i]) + 1);
                break;
            }
            last_open_errno = errno;
            if (options.verbose) {
                fprintf(stderr, "serial: cannot open %s: %s\n",
                        candidates.paths[i], strerror(last_open_errno));
            }
        }
        if (port.fd < 0) {
            if (options.once) {
                fprintf(stderr, "Could not open a serial port: %s\n",
                        strerror(last_open_errno));
                exit_code = 1;
                break;
            }
            helper_sleep_interruptible(HELPER_RECONNECT_DELAY_MS);
            continue;
        }
        if (options.verbose) {
            fprintf(stderr, "serial connected: %s\n", selected_path);
            fprintf(stderr, "probe: sending HELLO\n");
        }

        if (helper_wait_for_info(&port, options.verbose) != 0) {
            int saved_errno = errno;
            serial_close(&port);
            audio_ring_flush(&ring);
            pcm_resampler_reset(&resampler);
            if (g_stop_requested) {
                break;
            }
            fprintf(stderr, "HELLO/INFO probe failed: %s\n", strerror(saved_errno));
            if (options.once) {
                exit_code = 1;
                break;
            }
            next_candidate_index = (chosen_index + 1u) % candidates.count;
            helper_sleep_interruptible(HELPER_RECONNECT_DELAY_MS);
            continue;
        }

        if (!audio_sink_is_alive(&sink)) {
            serial_close(&port);
            audio_sink_stop(&sink);
            sink_running = false;
            audio_ring_flush(&ring);
            pcm_resampler_reset(&resampler);
            if (options.once) {
                exit_code = 1;
                break;
            }
            continue;
        }

        if (helper_begin_stream(&port) != 0) {
            int saved_errno = errno;
            (void)helper_send_stop_best_effort(&port);
            serial_close(&port);
            audio_ring_flush(&ring);
            pcm_resampler_reset(&resampler);
            if (g_stop_requested) {
                break;
            }
            fprintf(stderr, "START/PING barrier failed: %s\n", strerror(saved_errno));
            if (options.once) {
                exit_code = 1;
                break;
            }
            helper_sleep_interruptible(HELPER_RECONNECT_DELAY_MS);
            continue;
        }

        audio_ring_flush(&ring);
        pcm_resampler_reset(&resampler);
        if (options.verbose) {
            fprintf(stderr, "INFO verified; audio stream started\n");
        }

        session_result_t result =
            helper_run_session(&port, &ring, &resampler, &sink, options.verbose);

        (void)helper_send_stop_best_effort(&port);
        serial_close(&port);
        audio_ring_flush(&ring);
        pcm_resampler_reset(&resampler);

        if (!audio_sink_is_alive(&sink)) {
            audio_sink_stop(&sink);
            sink_running = false;
            if (result != SESSION_RESULT_STOPPED) {
                result = SESSION_RESULT_AUDIO_LOST;
            }
        }
        if (g_stop_requested || result == SESSION_RESULT_STOPPED) {
            break;
        }
        if (options.once) {
            if (result == SESSION_RESULT_ERROR || result == SESSION_RESULT_AUDIO_LOST) {
                exit_code = 1;
            }
            break;
        }
        next_candidate_index = chosen_index % candidates.count;
        helper_sleep_interruptible(HELPER_RECONNECT_DELAY_MS);
    }

    audio_ring_flush(&ring);
    if (sink_running) {
        audio_sink_stop(&sink);
    }
    return exit_code;
}
