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
                help: qsTr("Follows the game's rhythm instead of every small error in the game PC's timing. Standard is slightly steadier for a locked frame rate, but slower to follow one that changes.")}
        ]},
        {id: "core.audio-output.xanderfrangos.buffer", takes: "core.opus-sdl", name: "Audio Buffer (xanderfrangos)", contract: "audio-output/1", settings: [
            {key: "buffer", kind: "choice", label: qsTr("Buffer"), choices: ["Automatic", "10 ms", "15 ms", "20 ms", "30 ms", "40 ms", "50 ms", "60 ms", "80 ms"], default: "Automatic",
                help: qsTr("Automatic starts at 20 ms, grows when sound arrives late and shrinks again after a minute without trouble. A larger buffer means fewer gaps but later sound.")},
            {key: "backend", kind: "choice", label: qsTr("Linux sound system"), choices: ["Automatic", "PipeWire", "PulseAudio", "ALSA"], default: "Automatic",
                help: qsTr("Automatic is right unless the sound crackles or is missing.")}
        ]}
    ]
}
