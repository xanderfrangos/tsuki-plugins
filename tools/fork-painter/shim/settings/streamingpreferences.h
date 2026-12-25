#pragma once
// The parts of the fork's settings that its painter uses
#include <QString>
struct StreamingPreferences {
    enum PerformanceGraph
    {
        PG_INCOMING_FRAMETIME = 0,
        PG_BANDWIDTH = 1,
        PG_NETWORK_LATENCY = 2,
        PG_NETWORK_JITTER = 3,
        PG_NETWORK_DROPS = 4,
        PG_RENDERING_FRAMETIME = 5,
        PG_HOST_PROCESSING_LATENCY = 6,
        PG_REASSEMBLY = 7,
        PG_QUEUE_DEPTH = 8,
        PG_JITTER_DROPS = 9,
        PG_DECODING_FRAMETIME = 10,
        PG_DECODING_TIME = 11,
        PG_RENDERING_TIME = 12,
        PG_INCOMING_SMOOTHNESS = 13,
        PG_VRR_SMOOTHNESS = 14,
        PG_AUDIO_BUFFER = 15,
        PG_AUDIO_TROUBLE = 16,
        PG_AUDIO_DEVICE_INTERVAL = 17,
        PG_PRESENTATION_LATENESS = 18,
        // Timestamp pacing only
        PG_TS_BUFFER = 19,
        PG_TS_SMOOTHNESS = 20,
        PG_TS_SCHEDULE_ERROR = 21,
        PG_TS_CORRECTION = 22,
        PG_TS_VBLANK = 23,
        PG_TS_RELEASE = 24,
        // Needs capture timing from the host
        PG_CAPTURE_TO_DISPLAY_LATENCY = 25,
    };
    static QString performanceGraphName(int id) {
        switch (id) {
        case PG_INCOMING_FRAMETIME: return QStringLiteral("Incoming frametime");
        case PG_BANDWIDTH: return QStringLiteral("Bandwidth");
        case PG_NETWORK_LATENCY: return QStringLiteral("Network latency");
        case PG_NETWORK_JITTER: return QStringLiteral("Network jitter");
        case PG_NETWORK_DROPS: return QStringLiteral("Dropped by network");
        case PG_INCOMING_SMOOTHNESS: return QStringLiteral("Incoming smoothness (host)");
        case PG_RENDERING_FRAMETIME: return QStringLiteral("Rendering frametime");
        case PG_DECODING_FRAMETIME: return QStringLiteral("Decoding frametime");
        case PG_HOST_PROCESSING_LATENCY: return QStringLiteral("Host processing latency");
        case PG_REASSEMBLY: return QStringLiteral("Reassembly time");
        case PG_DECODING_TIME: return QStringLiteral("Decoding time");
        case PG_QUEUE_DEPTH: return QStringLiteral("Frame queue depth");
        case PG_RENDERING_TIME: return QStringLiteral("Rendering time");
        case PG_JITTER_DROPS: return QStringLiteral("Dropped by client pacer");
        case PG_PRESENTATION_LATENESS: return QStringLiteral("Lateness vs host timestamps");
        case PG_CAPTURE_TO_DISPLAY_LATENCY: return QStringLiteral("Capture to display latency");
        case PG_TS_BUFFER: return QStringLiteral("Pacing buffer vs lateness");
        case PG_TS_SMOOTHNESS: return QStringLiteral("Presented smoothness");
        case PG_TS_SCHEDULE_ERROR: return QStringLiteral("Pacing schedule error");
        case PG_TS_CORRECTION: return QStringLiteral("Smoothing shift");
        case PG_TS_VBLANK: return QStringLiteral("V-blank wait");
        case PG_TS_RELEASE: return QStringLiteral("Release to present");
        case PG_VRR_SMOOTHNESS: return QStringLiteral("VRR cadence smoothness");
        case PG_AUDIO_BUFFER: return QStringLiteral("Audio buffer");
        case PG_AUDIO_TROUBLE: return QStringLiteral("Audio underruns/gaps");
        case PG_AUDIO_DEVICE_INTERVAL: return QStringLiteral("Audio device timing");
        }
        return QString();
    }
};
