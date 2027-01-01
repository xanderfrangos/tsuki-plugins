import QtQuick
import "tsuki" as Tsuki

// Stream settings as one flat list of values, such as {size: "1920x1080", codec:
// "hevc"}. Tsuki's settings rows sit in here, never shown, to read what Tsuki
// saved, fill in what depends on something else and turn it into options. That
// way both launchers share what is saved and start streams the same way.
Item {
    id: options
    required property var refreshRates
    property bool smoothsFrames: false // FSR Frame Smoothing is installed
    property bool paces: false // our Timestamp Pacing is on, on Linux
    readonly property bool linux: Qt.platform.os === "linux"
    property string codec: ""
    property bool hdr: false
    property bool fullColor: false
    property var plain: ({}) // values that depend on nothing else
    readonly property bool canHdr: !!codec && codec !== "h264"
    readonly property string requested: codec ? codec + (canHdr && hdr ? "10" : "") + (fullColor ? "-444" : "") : ""
    readonly property var codecs: ["", "h264", "hevc", "av1", "pyrowave"]
    visible: false

    Tsuki.ModeSettings { id: mode; refreshRates: options.refreshRates; belowRefresh: vrr.active }
    Tsuki.BitrateIntent {
        id: rate
        streamWidth: mode.streamWidth; streamHeight: mode.streamHeight; fps: mode.fps
        codec: options.requested; hdr: options.canHdr && options.hdr
    }
    Tsuki.PresentationSettings { id: show; vrr: vrr.active }
    Tsuki.VrrVideoSettings { id: vrr; streamFps: mode.fps }
    Tsuki.InputSettings { id: input }

    function restore(p, timing, grayscale, overlay) {
        const wanted = p.codec || "", base = wanted.replace(/-444$/, "").replace(/10$/, "");
        vrr.restore(timing);
        codec = codecs.includes(base) ? base : "";
        fullColor = !!codec && wanted.endsWith("-444");
        hdr = p.hdr === true;
        rate.unlocked = p.unlocked === true;
        input.restore(p.input || {});
        show.restore(p);
        mode.restore(p.width, p.height, p.fps, p.fpsPreset);
        rate.restore(p.kbps);
        plain = {
            pace: Number.isInteger(p.pace) && p.pace >= 0 && p.pace <= 9999 ? p.pace : 0,
            decoder: ["software", "hardware"].includes(p.decoder) ? p.decoder : "auto",
            channels: [6, 8].includes(p.channels) ? p.channels : 2,
            muteHost: p.muteHost !== false, muteInactive: p.muteInactive === true, optimize: p.optimize !== false,
            stats: p.stats === true, tracing: p.tracing === true, grayscale: grayscale, overlay: overlay
        };
    }
    function profile() { // as Tsuki saves it
        return {
            width: mode.streamWidth, height: mode.streamHeight, fps: mode.fps, fpsPreset: mode.fpsPreset,
            codec: requested, hdr: hdr, kbps: rate.manualKbps, unlocked: rate.unlocked, pace: plain.pace, decoder: plain.decoder,
            channels: plain.channels, muteHost: plain.muteHost, muteInactive: plain.muteInactive, optimize: plain.optimize,
            stats: plain.stats, tracing: plain.tracing, input: input.snapshot(),
            display: show.savedMode, vsync: show.vsync, ultraLowLatency: show.ultraLowLatency, pacing: show.pacing
        };
    }
    function flat() {
        const v = vrr.values;
        return Object.assign({
            size: mode.streamWidth + "x" + mode.streamHeight, rate: mode.fpsPreset === "maximum" ? "maximum" : mode.fpsPreset + " " + mode.fps,
            kbps: rate.manualKbps, unlocked: rate.unlocked, codec: codec, hdr: hdr, fullColor: fullColor,
            display: show.savedMode, vsync: show.vsync, ultraLowLatency: show.ultraLowLatency, pacing: show.pacing,
            vrr: v[0] === 1, vrrBuffer: v[1], vrrTarget: v[2], vrrHistory: v[3], vrrTolerance: v[4], vrrSmooth: v[5] === 1
        }, plain, input.snapshot());
    }
    function load(f) {
        const size = f.size.split("x").map(Number), speed = f.rate.split(" ");
        restore(Object.assign({}, f, {width: size[0], height: size[1], fpsPreset: speed[0], fps: Number(speed[1]) || 60,
            codec: f.codec ? f.codec + (f.fullColor ? "-444" : "") : "", input: f}),
            // The buffer is text, such as "8ms", or a number of frames times 1000 in older settings
            [f.vrr, f.vrrBuffer, f.vrrTarget, f.vrrHistory, f.vrrTolerance, f.vrrSmooth].map(v => typeof v === "string" ? v : Number(v)).join(","), f.grayscale, f.overlay);
    }

    // What is saved for a PC, or with "" for PCs without saved settings
    function read(ep) { restore(backend.videoProfile(ep), backend.vrr(ep), backend.preference(ep, "grayscale"), backend.preference(ep, "overlay")); return flat(); }
    // The settings that differ from those of a PC, in the form Tsuki's sandbox takes
    function patch(ep, to) {
        const now = () => ({video: profile(), vrr: vrr.values.join(","), grayscale: plain.grayscale, overlay: plain.overlay});
        read(ep); const was = now();
        load(to); const want = now(), set = {}, video = {}, pads = {};
        for (const key of ["vrr", "grayscale", "overlay"]) if (want[key] !== was[key]) set[key] = want[key];
        for (const key in want.video) if (key !== "input" && key !== "tracing" && want.video[key] !== was.video[key]) video[key] = want.video[key];
        for (const key in want.video.input) if (want.video.input[key] !== was.video.input[key]) pads[key] = want.video.input[key];
        for (const pair of [["width", "height"], ["fps", "fpsPreset"]]) if (pair.some(key => key in video)) for (const key of pair) video[key] = want.video[key];
        if (Object.keys(pads).length) video.input = pads;
        if (Object.keys(video).length) set.video = video;
        return set;
    }
    function patched(ep, set) { // and back
        const p = backend.videoProfile(ep), video = set.video || {};
        restore(Object.assign({}, p, video, {input: Object.assign({}, p.input, video.input)}), set.vrr ?? backend.vrr(ep), set.grayscale ?? backend.preference(ep, "grayscale"), set.overlay ?? backend.preference(ep, "overlay"));
        return flat();
    }
    property bool sparing: false // Tsuki's sandbox takes only what changed
    function write(ep, to) { // returns whether there was something to save
        if (sparing) {
            const set = patch(ep, to);
            if (set.vrr) backend.saveVrr(ep, set.vrr);
            for (const name of ["grayscale", "overlay"]) if (name in set) backend.savePreference(ep, name, set[name]);
            if (set.video) backend.saveVideo(ep, set.video);
            return Object.keys(set).length > 0;
        }
        const was = read(ep), changed = Object.keys(to).filter(key => to[key] !== was[key]);
        load(to);
        if (changed.some(key => key.startsWith("vrr"))) backend.saveVrr(ep, vrr.values.join(","));
        for (const name of ["grayscale", "overlay"]) if (changed.includes(name)) backend.savePreference(ep, name, to[name]);
        if (changed.some(key => key === "vrr" || !(key.startsWith("vrr") || key === "grayscale" || key === "overlay")))
            backend.saveVideo(ep, Object.assign({}, backend.videoProfile(ep), profile()));
        return changed.length > 0;
    }
    // What can be chosen with these settings
    function inspect(f) {
        load(f);
        return {
            flat: flat(), fps: mode.fps, recommended: rate.recommended, from: rate.from, to: rate.to, pyro: rate.pyro,
            sizes: mode.resolutions().filter(r => r.w).map(r => [r.w + "x" + r.h, r.w + " × " + r.h]),
            rates: mode.frameRates().filter(r => r.n).map(r => [mode.selectedRate(r) ? flat().rate : r.custom ? "custom " + r.n : r.n === mode.maximumPreset ? "maximum" : "fixed " + r.n, r.n])
        };
    }
    function validSize(w, h) { return mode.validSize(w, h); }
    // The same options, in the same order, as play() in Tsuki's Main.qml.
    function args(id, resume) {
        const list = [id, resume ? "--resume" : "--launch",
            "--mode=" + mode.streamWidth + "x" + mode.streamHeight + "x" + mode.fps, "--bitrate=" + rate.value];
        list.push(...videoArgs());
        if (linux && smoothsFrames) list.push("--repair-tolerance-us=" + (vrr.active ? vrr.values[4] : 500));
        if (show.requestUltraLowLatency) list.push("--ultra-low-latency");
        if (rate.pyro && plain.pace) list.push("--packet-pace=" + plain.pace);
        list.push("--desktop=" + input.desktop, "--pad=" + input.pad);
        if (plain.stats) list.push("--stats");
        list.push("--channels=" + plain.channels);
        if (!plain.muteHost) list.push("--host-speakers");
        if (plain.muteInactive) list.push("--mute-inactive");
        if (plain.optimize) list.push("--optimize");
        if (plain.tracing && backend.diagnosticsDir()) list.push("--trace-dir=" + backend.diagnosticsDir());
        if (codec && !(linux && requested === "h264")) list.push("--profile=" + requested + (canHdr && hdr ? "-hdr" : ""));
        if (plain.grayscale) list.push("--grayscale");
        if (plain.overlay) list.push("--overlay");
        return list;
    }
    function videoArgs() {
        // Without VRR, Tsuki on Linux only asks Timestamp Pacing for a time with frame pacing
        const asks = paces && show.vsync && !show.requestUltraLowLatency && !vrr.active;
        const shown = !linux ? "--presentation=" + show.request : asks ? show.sdlPresentation.replace(/0$/, "1") : show.sdlPresentation;
        return [shown, "--vrr=" + vrr.request, "--decoder=" + plain.decoder];
    }
    function demoArgs() { // Tsuki's test clip
        return videoArgs().concat(show.requestUltraLowLatency ? ["--ultra-low-latency"] : [], plain.stats ? ["--stats"] : []);
    }
}
