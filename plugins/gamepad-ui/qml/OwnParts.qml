import QtQuick

// Settings pages for our plugins that take the place of a part of Tsuki, which is
// how they get into the AppImage. Tsuki has no page for those, so these have the
// same form as the ones it gives, and PluginStore keeps the values. IDs and keys
// are those of the Windows plugins. common/file_settings.h reads them. The sound
// has no switch: Tsuki would be silent without this part. install.sh can leave it out.
QtObject {
    readonly property var pages: [
        {id: "core.vrr.xanderfrangos.timestamp", takes: "core.vrr", name: "Timestamp Pacing (xanderfrangos)", contract: "video-pacing/1", settings: [
            {key: "pacing", kind: "boolean", label: qsTr("Use Timestamp Pacing"), default: false,
                help: qsTr("Shows each frame at the time the game PC captured it. Works best with VRR. Needs VRR or V-Sync, and takes the place of Tsuki's timing for them.")},
            {key: "smoothing", kind: "choice", label: qsTr("Smoothing"), choices: ["Off", "Light", "Standard"], default: "Light",
                help: qsTr("Follows the game's rhythm instead of every small error in the game PC's timing. Standard is slightly steadier for a locked frame rate, but slower to follow one that changes.")},
            {key: "target", kind: "integer", label: qsTr("Frames ready on time (per 1000)"), min: 900, max: 999, default: 990, help: qsTr("Higher values show fewer late frames but add delay.")},
            {key: "min_buffer_ms", kind: "integer", label: qsTr("Smallest buffer (ms)"), min: 0, max: 20, default: 2, help: ""},
            {key: "max_buffer_ms", kind: "integer", label: qsTr("Largest buffer (ms)"), min: 1, max: 30, default: 16, help: ""},
            {key: "vsync_margin_us", kind: "integer", label: qsTr("Refresh margin (µs)"), min: 250, max: 8000, default: 2000,
                help: qsTr("How long before a refresh each frame is handed over, on a screen without VRR. In Steam's Game Mode, 2000 means the 4500 it needs.")}
        ]},
        {id: "core.audio-output.xanderfrangos.buffer", takes: "core.opus-sdl", name: "Audio Buffer (xanderfrangos)", contract: "audio-output/1", settings: [
            {key: "buffer", kind: "choice", label: qsTr("Buffer"), choices: ["Automatic", "10 ms", "15 ms", "20 ms", "30 ms", "40 ms", "50 ms", "60 ms", "80 ms"], default: "Automatic",
                help: qsTr("Automatic starts at 20 ms, grows when sound arrives late and shrinks again after a minute without trouble. A larger buffer means fewer gaps but later sound.")},
            {key: "backend", kind: "choice", label: qsTr("Linux sound system"), choices: ["Automatic", "PipeWire", "PulseAudio", "ALSA"], default: "Automatic",
                help: qsTr("Automatic is right unless the sound crackles or is missing.")}
        ]}
    ]
}
