import QtQuick
import "tsuki" as Tsuki

// A PC's stream settings. Tsuki's settings rows sit in here, never shown, to
// hold the values and turn them into options. That way both launchers share
// what is saved and start streams with the same options.
Item {
    id: options
    required property var refreshRates
    property string endpoint: ""
    property var saved: ({})
    property string codec: ""
    property bool hdr: false
    property bool fullColor: false
    property int channels: 2
    property bool muteHost: true
    property bool stats: false
    readonly property bool canHdr: !!codec && codec !== "h264"
    readonly property string requested: codec ? codec + (canHdr && hdr ? "10" : "") + (fullColor ? "-444" : "") : ""
    readonly property bool swapPad: input.swapPad
    visible: false

    Tsuki.ModeSettings { id: mode; refreshRates: options.refreshRates; belowRefresh: vrr.active }
    Tsuki.BitrateIntent {
        id: rate
        streamWidth: mode.streamWidth; streamHeight: mode.streamHeight; fps: mode.fps
        codec: options.requested; hdr: options.canHdr && options.hdr
    }
    Tsuki.PresentationSettings { id: show; vrr: options.vrrOn }
    Tsuki.VrrVideoSettings {
        id: vrr
        onEdited: (settings, rateChanged) => { backend.saveVrr(options.endpoint, settings); if (rateChanged) options.save(); }
    }
    Tsuki.InputSettings { id: input }
    readonly property bool vrrOn: vrr.active

    function restore(ep) {
        endpoint = ep;
        const p = saved = backend.videoProfile(ep);
        const wanted = p.codec || "";
        const base = wanted.replace(/-444$/, "").replace(/10$/, "");
        vrr.restore(backend.vrr(ep));
        codec = codecs.some(c => c[0] === base) ? base : "";
        fullColor = !!codec && wanted.endsWith("-444");
        hdr = p.hdr === true;
        rate.unlocked = p.unlocked === true;
        input.restore(p.input || {});
        show.restore(p);
        mode.restore(p.width, p.height, p.fps, p.fpsPreset);
        rate.restore(p.kbps);
        channels = [2, 6, 8].includes(p.channels) ? p.channels : 2;
        muteHost = p.muteHost !== false;
        stats = p.stats === true;
    }
    // Settings that have no row here stay as Tsuki saved them.
    function save() {
        saved = Object.assign({}, saved, {
            width: mode.streamWidth, height: mode.streamHeight, fps: mode.fps, fpsPreset: mode.fpsPreset,
            codec: requested, hdr: hdr, kbps: rate.manualKbps, channels: channels, muteHost: muteHost, stats: stats,
            vsync: show.vsync, ultraLowLatency: show.ultraLowLatency, pacing: show.pacing
        });
        backend.saveVideo(endpoint, saved);
    }
    // The same options, in the same order, as play() in Tsuki's Main.qml.
    function args(id, resume) {
        const p = saved, decoder = ["auto", "software", "hardware"].includes(p.decoder) ? p.decoder : "auto";
        const list = [id, resume ? "--resume" : "--launch",
            "--mode=" + mode.streamWidth + "x" + mode.streamHeight + "x" + mode.fps, "--bitrate=" + rate.value,
            "--presentation=" + show.request, "--decoder=" + decoder, "--vrr=" + vrr.request];
        if (show.requestUltraLowLatency) list.push("--ultra-low-latency");
        if (rate.pyro && Number.isInteger(p.pace) && p.pace > 0 && p.pace <= 9999) list.push("--packet-pace=" + p.pace);
        list.push("--desktop=" + input.desktop, "--pad=" + input.pad);
        if (stats) list.push("--stats");
        list.push("--channels=" + channels);
        if (!muteHost) list.push("--host-speakers");
        if (p.muteInactive === true) list.push("--mute-inactive");
        if (p.optimize !== false) list.push("--optimize");
        if (p.tracing === true && backend.diagnosticsDir()) list.push("--trace-dir=" + backend.diagnosticsDir());
        if (codec) list.push("--profile=" + requested + (canHdr && hdr ? "-hdr" : ""));
        if (backend.preference(endpoint, "grayscale")) list.push("--grayscale");
        if (backend.preference(endpoint, "overlay")) list.push("--overlay");
        return list;
    }

    // What the settings page shows, and what left, right and select do there.
    readonly property var codecs: [["", qsTr("Automatic")], ["h264", "H.264"], ["hevc", "HEVC"], ["av1", "AV1"], ["pyrowave", "PyroWave"]]
    readonly property var layouts: [[2, qsTr("Stereo")], [6, qsTr("5.1 surround")], [8, qsTr("7.1 surround")]]
    function flag(on) { return on ? qsTr("On") : qsTr("Off"); }
    readonly property var rows: [
        {key: "size", label: qsTr("Resolution"), value: mode.streamWidth + " × " + mode.streamHeight},
        {key: "fps", label: qsTr("Frame rate"), value: qsTr("%1 FPS").arg(mode.fps)},
        {key: "rate", label: qsTr("Bitrate"), value: rate.manualKbps ? qsTr("%1 Mbps").arg(rate.value / 1000) : qsTr("Automatic, %1 Mbps").arg(rate.value / 1000)},
        {key: "codec", label: qsTr("Video codec"), value: codecs.find(c => c[0] === codec)[1]},
        {key: "hdr", label: qsTr("HDR"), value: canHdr ? flag(hdr) : qsTr("Needs HEVC, AV1 or PyroWave"), off: !canHdr},
        {key: "color", label: qsTr("Full color (4:4:4)"), value: codec ? flag(fullColor) : qsTr("Needs a chosen codec"), off: !codec},
        {key: "vrr", label: qsTr("VRR"), value: flag(vrrOn)},
        {key: "vsync", label: qsTr("V-Sync"), value: flag(show.vsync)},
        {key: "ultra", label: qsTr("Ultra Low Latency"), value: show.vsync ? flag(show.ultraLowLatency) : qsTr("Needs V-Sync"), off: !show.vsync},
        {key: "pacing", label: qsTr("Frame pacing"), value: vrrOn ? qsTr("Not used with VRR") : show.vsync ? flag(show.pacing) : qsTr("Needs V-Sync"), off: vrrOn || !show.vsync},
        {key: "audio", label: qsTr("Speakers"), value: layouts.find(l => l[0] === channels)[1]},
        {key: "mute", label: qsTr("Mute the PC while streaming"), value: flag(muteHost)},
        {key: "stats", label: qsTr("Show stats while streaming"), value: flag(stats)}
    ]
    // by is -1 or 1 for left and right, or 0 for select, which goes around.
    function change(index, by) {
        const row = rows[index];
        if (!row || row.off) return;
        const next = (list, at) => by ? list[Math.max(0, Math.min(list.length - 1, at + by))] : list[(at + 1) % list.length];
        const toggled = now => by ? by > 0 : !now;
        switch (row.key) {
        case "size": {
            const list = mode.resolutions().filter(r => r.w);
            const to = next(list, list.findIndex(r => r.w === mode.streamWidth && r.h === mode.streamHeight));
            mode.streamWidth = to.w; mode.streamHeight = to.h;
            break;
        }
        case "fps": {
            const list = mode.frameRates().filter(r => r.n);
            const to = next(list, list.findIndex(r => mode.selectedRate(r)));
            mode.selectRate(to.n, to.custom);
            break;
        }
        case "rate": { // automatic sits below the lowest
            const step = rate.pyro ? 25000 : 5000, now = rate.manualKbps;
            const to = !by ? 0 : now ? (by > 0 ? Math.floor(now / step) + 1 : Math.ceil(now / step) - 1) * step
                                     : by > 0 ? Math.ceil(rate.recommended / step) * step : 0;
            rate.manualKbps = to > 0 ? Math.min(rate.to, to) : 0;
            break;
        }
        case "codec":
            codec = next(codecs, codecs.findIndex(c => c[0] === codec))[0];
            if (!codec) fullColor = false;
            rate.changedFamily();
            break;
        case "hdr": hdr = toggled(hdr); break;
        case "color": fullColor = toggled(fullColor); rate.changedFamily(); break;
        case "vrr": vrr.change(0, toggled(vrrOn) ? 1 : 0); return; // saves by itself
        case "vsync": show.vsync = toggled(show.vsync); break;
        case "ultra": show.ultraLowLatency = toggled(show.ultraLowLatency); break;
        case "pacing": show.pacing = toggled(show.pacing); break;
        case "audio": channels = next(layouts, layouts.findIndex(l => l[0] === channels))[0]; break;
        case "mute": muteHost = toggled(muteHost); break;
        case "stats": stats = toggled(stats); break;
        }
        save();
    }
}
