import QtQuick

// Every row of the settings page, for the scope it shows. Rows that a plugin
// adds come from the settings that plugin has, so they are gone when it is.
// Row: {key, kind, section, label, help, off, trouble, text, set, ...} with kind
//   head (a section), sub (a smaller heading), flag, pick {list}, number {from, to, step, show}, action, text,
//   away {away}, which only Tsuki can change, and opens there
QtObject {
    id: model
    required property var engine
    required property var scopes
    required property var store
    required property var updates
    required property var preferences
    property var app // Main.qml, for the actions
    property var scope: ({kind: "all"})
    property var info: null // from StreamOptions.inspect
    property var now: ({})
    property var under: null // the PC's or the global values below these
    property var own: ({}) // the ones that were set for a game, even if the PC has the same
    property var others: [] // for all PCs: [{name, flat}] of each
    property string note: "" // why something couldn't be done
    property bool reducedMotion: false
    property bool discovers: true
    property bool prereleases: false
    readonly property bool all: scope.kind === "all"
    readonly property bool linux: Qt.platform.os === "linux"
    readonly property var rows: info ? build() : []
    signal stored

    readonly property string timestamp: "core.vrr.xanderfrangos.timestamp"
    readonly property string scaler: store.scaler
    readonly property string picture: "core.video-draw.xanderfrangos.picture"
    readonly property string frames: store.frames
    readonly property string sound: "core.audio-output.xanderfrangos.buffer"
    readonly property string pads: "core.controller-source.xanderfrangos.pads"
    readonly property string graphs: "core.video-draw.xanderfrangos.graphs"
    readonly property string menu: "core.video-draw.xanderfrangos.moonlight-menu"
    readonly property string repair: store.repair
    // Tsuki on Linux only asks Timestamp Pacing for times with frame pacing on, so StreamOptions turns that on for it.
    // Not if another plugin does the pacing. The sandbox doesn't tell, so there it goes by the setting alone
    readonly property bool paces: store.linux && !!store.page(timestamp) && store.value(timestamp, "pacing") === true && !store.idle(timestamp)
    function unpaced() { // why Timestamp Pacing isn't used with the settings for all PCs, or nothing
        if (!store.page(timestamp) || store.value(timestamp, "pacing") !== true) return "";
        if (store.idle(timestamp)) return store.idle(timestamp);
        if (now.vrr) return now.vsync && !store.linux ? qsTr("With VRR, V-Sync has to be off for this.") : "";
        if (!now.vsync) return qsTr("Needs V-Sync or VRR.");
        return now.ultraLowLatency ? qsTr("Ultra Low Latency has to be off for this.") : paces || now.pacing ? "" : qsTr("Needs Frame pacing.");
    }
    // Which of several plugins does a job, without the sandbox
    function picker(key, id, label) {
        const c = store.choice(id);
        if (!c) return [];
        const none = qsTr("Tsuki uses none until you choose one."), some = qsTr("%1 does this until you choose.").arg(store.nameOf(c.active[0] || ""));
        return [{key: key, kind: "action", label: label, help: qsTr("Only one plugin can do this. Applies to the next stream."), text: c.needed ? qsTr("Needs a choice") : store.nameOf(c.active[0] || ""),
            trouble: !c.needed ? "" : c.active.length ? some : none, run: () => app.pickPlugin(c)}];
    }

    function open(to) {
        scope = to; note = "";
        reducedMotion = backend.reducedMotion(); discovers = backend.autoDiscovery(); prereleases = updates.notifyPrereleases;
        refresh();
    }
    function refresh() {
        const base = scopes.under(scope);
        others = all ? scopes.endpoints().map(ep => ({name: app.pcName(ep), flat: scopes.read(ep)})) : [];
        own = scopes.own(scope);
        info = engine.inspect(scopes.values(scope)); under = base; now = info.flat;
    }
    function change(what) {
        const to = engine.inspect(Object.assign({}, now, what)).flat; // some values limit others
        if (!scopes.save(scope, to)) note = qsTr("Could not save this.");
        refresh();
        stored();
    }
    function apart(row) { return "fallback" in row ? row.value !== row.fallback : !!under && (row.keys || [row.key]).some(key => key in now && (key in own || now[key] !== under[key])); }
    function resetText(row) { return "fallback" in row ? qsTr("Use default") : scope.kind === "game" ? qsTr("Use PC setting") : qsTr("Use global setting"); }
    function reset(row) {
        const keys = row.keys || [row.key], back = {};
        if ("fallback" in row) return row.set(row.fallback);
        if (scope.kind === "game") return drop(keys);
        for (const key of keys) back[key] = under[key];
        change(back);
    }
    function drop(keys) {
        if (!scopes.drop(scope, keys)) note = qsTr("Could not save this.");
        refresh();
        stored();
    }
    function status(row) { // for one PC or game
        if (!under || !row.say) return "";
        const base = row.say(under);
        if (scope.kind === "game") return apart(row) ? qsTr("Set for this game. PC setting: %1").arg(base) : qsTr("Uses the PC setting");
        return apart(row) ? qsTr("Set for this PC. Global setting: %1").arg(base) : qsTr("Uses the global setting");
    }
    function elsewhere(row) { // for all PCs: the ones that go their own way
        if (!all || !row?.say) return "";
        const names = others.filter(pc => (row.keys || [row.key]).some(key => pc.flat[key] !== now[key])).map(pc => pc.name);
        return names.length ? qsTr("Different for %1.").arg(names.join(", ")) : "";
    }

    function onOff(on) { return on ? qsTr("On") : qsTr("Off"); }
    // Rows for stream settings
    function flag(key, label, help, more) { return Object.assign({key: key, kind: "flag", label: label, help: help, value: now[key], text: onOff(now[key]), say: f => onOff(f[key]), set: v => change({[key]: v})}, more); }
    function pick(key, label, help, list, more) {
        const say = f => { const found = list.find(one => one[0] === f[key]); return found ? found[1] : qsTr("Custom"); };
        return Object.assign({key: key, kind: "pick", label: label, help: help, list: list, value: now[key], text: say(now), say: say, set: v => change({[key]: v})}, more);
    }
    function number(key, label, help, from, to, step, show, more) {
        return Object.assign({key: key, kind: "number", label: label, help: help, value: now[key], from: from, to: to, step: step, show: show, text: show(now[key]), say: f => show(f[key]), set: v => change({[key]: v})}, more);
    }
    function action(key, label, help, run, more) { return Object.assign({key: key, kind: "action", label: label, help: help, run: run, text: ""}, more); }

    function video() {
        const f = now, i = info, mbps = v => qsTr("%1 Mbps").arg(v / 1000), pyro = f.codec === "pyrowave";
        return [
            pick("size", qsTr("Resolution"), qsTr("The picture size to ask the game PC for."), i.sizes, {say: s => s.size.replace("x", " × "), custom: {
                title: qsTr("Resolution"), hint: "2560×1440", right: "×", valid: s => { const n = s.split("×").map(Number); return n.length === 2 && engine.validSize(n[0], n[1]); }, then: s => change({size: s.replace("×", "x")})}}),
            pick("rate", qsTr("Frame rate"), qsTr("How many frames per second the game PC should send."), i.rates.map(r => [r[0], qsTr("%1 FPS").arg(r[1])]), {
                text: qsTr("%1 FPS").arg(i.fps), say: s => s.rate === "maximum" ? qsTr("Highest for the display") : qsTr("%1 FPS").arg(s.rate.split(" ")[1]), custom: {
                title: qsTr("Frame rate"), hint: "120", valid: s => /^\d+$/.test(s) && Number(s) >= 10 && Number(s) <= 9999, then: s => change({rate: "custom " + Number(s)})}}),
            number("kbps", qsTr("Bitrate"), qsTr("Lower it on slower connections. Raise it for a better picture."), i.from, i.to, pyro ? 25000 : 5000, mbps, {
                text: f.kbps ? mbps(f.kbps) : qsTr("Automatic, %1").arg(mbps(i.recommended)), say: s => s.kbps ? mbps(s.kbps) : qsTr("Automatic"), automatic: 0, start: i.recommended, unit: 1000, title: qsTr("Bitrate in Mbps")}),
            flag("unlocked", qsTr("Unlock bitrate limit"), qsTr("Experimental. Allows up to 500 Mbps for codecs other than PyroWave.")),
            pick("codec", qsTr("Video codec"), qsTr("Automatic picks one that both PCs support. PyroWave is for fast wired networks."), [["", qsTr("Automatic")], ["h264", "H.264"], ["hevc", "HEVC"], ["av1", "AV1"], ["pyrowave", "PyroWave"]],
                {set: v => change(v ? {codec: v} : {codec: v, fullColor: false})}),
            flag("hdr", qsTr("HDR"), qsTr("Needs HDR on the game PC and on this display."), {off: f.codec && f.codec !== "h264" ? "" : qsTr("Needs HEVC, AV1 or PyroWave")}),
            flag("fullColor", qsTr("Full color (YUV 4:4:4)"), qsTr("Sharper colored text. Good for desktops, not worth it for fast games."), {off: f.codec ? "" : qsTr("Needs a chosen codec")}),
            flag("grayscale", qsTr("Grayscale"), ""),
            pick("decoder", qsTr("Video decoder"), qsTr("Whether the graphics card or the processor decodes the video."), [["auto", qsTr("Automatic")], ["software", qsTr("Software")], ["hardware", qsTr("Hardware")]]),
            ...(pyro ? [number("pace", qsTr("PyroWave packet speed"), qsTr("How fast packets are sent, not the picture's bitrate."), 0, 9999, 50, v => v ? qsTr("%1 Mbps").arg(v) : qsTr("Automatic"), {title: qsTr("Packet speed in Mbps")})] : []),
            ...(pyro && scope.kind !== "game" && app?.canCalibrate ? [action("calibrate", qsTr("Calibrate PyroWave"), qsTr("Tests the network and this PC's graphics card, and picks settings from that."), () => app.calibrate(scope), {off: f.decoder === "software" ? qsTr("Needs the graphics card") : ""})] : [])
        ];
    }
    function display() {
        const f = now, adaptive = f.vrr || (f.vsync && f.ultraLowLatency), presets = {low: ["4ms", 9900, linux ? 120 : 60, 500], balanced: ["8ms", 9950, 120, 500], smooth: ["16ms", 9995, linux ? 120 : 300, 500]}; // as in Tsuki
        const keys = ["vrrBuffer", "vrrTarget", "vrrHistory", "vrrTolerance"], named = s => Object.keys(presets).find(name => keys.every((key, i) => s[key] === presets[name][i])) || "custom";
        const names = [["low", qsTr("Low Latency")], ["balanced", qsTr("Balanced")], ["smooth", qsTr("Smooth")]], again = qsTr("Applies to the next stream.");
        const fixed = (v, digits) => Number(v).toLocaleString(Qt.locale(), "f", digits);
        const buffer = v => typeof v === "string" ? qsTr("%1 ms").arg(parseInt(v)) : qsTr("%1 frames").arg(fixed(v / 1000, 2)); // older settings have frames
        const rows = [
            pick("display", qsTr("Display mode"), qsTr("Full screen usually performs best. Borderless works better with overlays and Alt+Tab."), [["fullscreen", qsTr("Full screen")], ["borderless", qsTr("Borderless window")], ["windowed", qsTr("Window")]],
                {off: adaptive ? f.vrr ? qsTr("Borderless with VRR") : qsTr("Borderless with Ultra Low Latency") : ""}),
            flag("vsync", qsTr("V-Sync"), qsTr("Prevents tearing. Turning it off can reduce delay.")),
            flag("ultraLowLatency", qsTr("Ultra Low Latency"), qsTr("Keeps only one frame waiting for the display."), {off: f.vsync ? "" : qsTr("Needs V-Sync")}),
            flag("pacing", qsTr("Frame pacing"), qsTr("Spreads frames evenly on a display with a fixed refresh rate."), {off: f.vrr ? qsTr("Not used with VRR") : !f.vsync ? qsTr("Needs V-Sync") : paces && !f.ultraLowLatency ? away ? qsTr("On for Timestamp Pacing") : qsTr("Timestamp Pacing does this") : ""}),
            flag("vrr", qsTr("VRR"), qsTr("Variable refresh rate, for G-SYNC and FreeSync displays. The highest frame rate moves a little below the display's."))
        ];
        if (f.vrr) rows.push(
            {key: "vrrPreset", kind: "pick", keys: keys, label: qsTr("VRR timing"), help: qsTr("Fills in the four values below. Smooth adds delay for steadier frames."), list: names, value: named(f),
                text: names.find(n => n[0] === named(f))?.[1] || qsTr("Custom"), say: s => names.find(n => n[0] === named(s))?.[1] || qsTr("Custom"),
                set: v => { const to = {}; keys.forEach((key, i) => to[key] = presets[v][i]); change(to); }},
            number("vrrBuffer", qsTr("Largest buffer"), qsTr("How long frames may wait to even out their timing."), 1, 50, 1, buffer, {
                value: typeof f.vrrBuffer === "string" ? parseInt(f.vrrBuffer) : Math.max(1, Math.min(50, Math.round(f.vrrBuffer / info.fps))), // as Tsuki turns frames into ms
                set: v => change({vrrBuffer: v + "ms"}), title: qsTr("Largest buffer in milliseconds")}),
            number("vrrTarget", qsTr("Timing target"), qsTr("How smooth the timing should be. The buffer grows until this is reached."), 9000, 9999, 50, v => fixed(v / 100, 2) + "%", {unit: 100, title: qsTr("Timing target in percent")}),
            number("vrrHistory", qsTr("History"), qsTr("How much recent timing counts."), 10, 300, 10, v => qsTr("%1 seconds").arg(v), {title: qsTr("History in seconds")}),
            number("vrrTolerance", qsTr("Tolerance"), qsTr("How far off a frame may be before it counts as uneven."), 250, 2000, 250, v => fixed(v / 1000, 2) + " ms", {unit: 1000, title: qsTr("Tolerance in milliseconds")}),
            flag("vrrSmooth", qsTr("Smooth VRR timing"), qsTr("Evens out small changes in the game PC's frame timing. Can add a little delay.")));
        if (away) rows.push(...(all ? tsukiRows.smoothing : []));
        else if (all && store.page(repair)?.settings.some(s => s.key === "enabled"))
            rows.push(...plugin(repair, {enabled: {label: qsTr("FSR Frame Smoothing"), help: linux ? qsTr("Evens out microstuttering by moving frames that arrive early or late. Adds up to a frame of delay.") : qsTr("Evens out microstuttering by moving frames that arrive early or late. Needs VRR and adds up to a frame of delay. Can't be used with upscalers and picture effects."), trouble: store.scaling.smoothed ? qsTr("Upscalers and picture effects have to be off for this.") : ""}}, ["enabled"]));
        for (const row of rows) if (!row.help.includes(again) && !row.plugin) row.help += " " + again;
        return rows;
    }

    // Rows for a plugin's settings. words replaces labels and help, only limits which.
    readonly property var steps: ({ls1_sharpness: 25})
    function plugin(id, words, only) {
        const page = store.page(id);
        if (!page) return [];
        return page.settings.filter(s => !only || only.includes(s.key)).map(s => {
            const value = store.value(id, s.key), set = v => store.set(id, s.key, v);
            const row = Object.assign({key: id + "/" + s.key, plugin: id, label: s.label, help: s.help || "", value: value, fallback: s.default, set: set}, words?.[s.key]);
            if (s.key === "enabled" && (id === scaler || id === frames)) return Object.assign(row, {kind: "flag", value: store.scaling.on, text: onOff(store.scaling.on), mixed: store.scaling.mixed, trouble: store.scaling.trouble, set: v => store.scale(v),
                help: qsTr("Turns both halves of it on or off, which only work together. FSR Frame Smoothing has to be off.")});
            if (s.kind === "boolean") return Object.assign(row, {kind: "flag", text: onOff(value)});
            if (s.kind === "choice") return Object.assign(row, {kind: "pick", list: s.choices.map(c => [c, c]), text: String(value)});
            if (s.kind !== "integer") return {key: row.key, plugin: id, kind: "text", label: row.label, help: qsTr("This kind of setting can't be changed here."), text: String(value)};
            const range = s.max - s.min;
            return Object.assign(row, {kind: "number", from: s.min, to: s.max, step: steps[s.key] || (range <= 30 ? 1 : range <= 100 ? 5 : Math.pow(10, Math.floor(Math.log10(range)) - 1)), show: v => String(v), text: String(value), title: s.label});
        });
    }
    // Only its switch while a plugin is off
    function switched(id, key) { const rows = plugin(id); return store.value(id, key) ? rows : rows.filter(row => row.key === id + "/" + key); }
    function timing() {
        return picker("pacing plugin", timestamp, qsTr("Which plugin does the pacing")).concat(switched(timestamp, "pacing").map(row => row.key === timestamp + "/pacing" ? Object.assign(row, {trouble: unpaced()}) : row));
    }
    function scaling() { return picker("picture plugin", store.page(scaler) ? scaler : picture, qsTr("Which plugin does the picture effects")).concat(upscalers(), switched(picture, "enabled")); } // the last is for the sandbox
    function upscalers() {
        if (!store.page(scaler)) return [];
        const now = store.scaling, on = now.on, value = key => store.value(scaler, key);
        const first = {key: "scaling", plugin: scaler, kind: "flag", label: qsTr("Upscalers and picture effects"), value: on, mixed: now.mixed, trouble: now.trouble, text: onOff(on), set: v => store.scale(v),
            help: qsTr("While this is on, PyroWave can't decode straight into graphics memory, which adds a little delay.")};
        const sharp = {FSR1: "fsr1_sharpness", MAKO: "mako_sharpness", LS1: "ls1_sharpness"};
        const hdr = {upscaler: {trouble: value("upscaler") === "LS1" && model.now.hdr ? qsTr("LS1 needs HDR to be off.") : ""}};
        return [first].concat(on ? plugin(scaler, hdr).filter(row => {
            const key = row.key.split("/")[1];
            return key !== "enabled" && (!key.endsWith("_sharpness") || key === sharp[value("upscaler")]) && (key !== "temporal" || value("dithering") !== "Off");
        }) : []);
    }

    // In Tsuki's sandbox, only Tsuki can change the settings of plugins. So there each plugin has one
    // row, which says what is saved and opens the rest in Tsuki's window.
    readonly property bool away: store.elsewhere
    function handed(id, label, keys, help, trouble) {
        const page = store.page(id);
        if (!page) return [];
        const main = page.settings.find(s => s.key === (id === timestamp ? "pacing" : "enabled") && s.kind === "boolean"), on = !main || page.config[main.key] === true;
        const says = s => s.kind === "boolean" ? onOff(page.config[s.key] === true) : String(page.config[s.key]);
        const shown = on ? page.settings.filter(s => keys?.includes(s.key)) : [], rest = page.settings.filter(s => s !== main).slice(0, 3);
        return [{key: id + "/tsuki", plugin: id, kind: app?.canShow ? "away" : "text", away: qsTr("Change in Tsuki"), label: label || page.name, trouble: trouble || "",
            text: page.invalid ? qsTr("Can't be read") : (main ? [onOff(on)] : []).concat(shown.map(says)).join(" · "),
            help: page.invalid ? qsTr("The saved settings of this plugin can't be read, so Tsuki uses its defaults.") : help ?? rest.map(s => s.label + ": " + says(s)).join(" · "),
            run: () => app.inTsuki(id, () => store.manager.showSettings(id))}];
    }
    function switching(key, label, help, plugins, text) { // to Tsuki's launcher, which takes the place of this one
        return app?.canSwitch ? [{key: key, kind: "away", away: qsTr("Switch to Tsuki"), label: label, help: help, text: text || "", run: () => app.askSwitch(plugins)}] : [];
    }
    readonly property var tsukiRows: !away ? ({}) : ({
        timing: handed(timestamp, qsTr("Timestamp Pacing"), ["smoothing"], qsTr("Shows each frame at the time the game PC captured it. This is what is saved, not whether it is in use."), unpaced())
            .concat(store.page(timestamp) ? switching("pacing plugin", qsTr("Which plugin does the pacing"), qsTr("Only one can, and Tsuki uses none until you pick one. This is under Core on Tsuki's plugin page."), true, qsTr("Not known here")) : []),
        smoothing: handed(repair, qsTr("FSR Frame Smoothing"), [], qsTr("Evens out microstuttering by moving frames that arrive early or late. Can't be used with upscalers and picture effects."), store.scaling.smoothed ? qsTr("Upscalers and picture effects have to be off for this.") : ""),
        picture: [...handed(scaler, qsTr("Upscalers and picture effects"), ["upscaler"], qsTr("Also needs the frame copy and a graphics card, which the next rows are about. LS1 only works with SDR streams."), store.scaling.trouble),
            ...handed(frames, qsTr("Frame copy for upscalers"), [], qsTr("The other half of the upscalers. Turn both on or both off. While it is on, PyroWave can't decode straight into graphics memory, which adds a little delay."), store.scaling.mixed || !store.page(scaler) ? store.scaling.trouble : ""),
            ...(!store.runs(scaler) ? [] : [...switching("scaler card", qsTr("Graphics card for the upscalers"), qsTr("In the sandbox, they need the one you pick under \"GPU for custom shaders\". That is under Core on Tsuki's plugin page. Without one, Tsuki scales the picture."), true, qsTr("Not known here")),
                ...(store.value(scaler, "upscaler") === "LS1" ? switching("scaler files", qsTr("Shader files for LS1"), qsTr("Pick Lossless.dll from Lossless Scaling under \"Optional shader files\", on the same page as the graphics card. Needed again after each update of these plugins."), true, qsTr("Not known here")) : [])]),
            ...handed(picture, qsTr("Picture effects"), [])],
        sound: handed(sound, qsTr("Audio Buffer"), ["buffer"]),
        pads: handed(pads, qsTr("Controllers plugin"), [], qsTr("Keeps the order of controllers, and opens the in-stream menu with the shortcut you choose. DualSense adaptive triggers, light bar, speaker and detailed haptics only work while this is off.")),
        menu: [...handed(menu, qsTr("In-stream menu"), []),
            ...(store.page(menu) ? handed(pads, qsTr("Shortcut for the menu")).map(row => Object.assign(row, {key: row.key + " shortcut", help: qsTr("A setting of the Controllers plugin. Start+Y always works."),
                text: store.page(pads).config.enabled === false ? "Start+Y" : String(store.page(pads).config.sandbox_shortcut ?? "").replace("Only ", "")})) : [])],
        graphs: handed(graphs, qsTr("Performance Graphs"), ["shows"])
    })
    readonly property var placed: [timestamp, repair, scaler, frames, picture, sound, pads, menu, graphs]
    readonly property var further: !away ? [] : store.manager.settingsPages.filter(page => !placed.includes(page.id))
    readonly property var tools: !away ? [] : [{key: "tools", kind: "text", label: qsTr("Launcher tools"), text: qsTr("F9 or Start+Back+Y"), help: qsTr("Opens Tsuki's window for updates, the setup guide, and recording and exporting frame timing.")}]
    function unread() { // in place of the plugins
        if (store.manager.loaded) return [];
        const row = {key: "plugins", label: qsTr("Plugin settings"), help: "", text: qsTr("Reading...")};
        if (!store.unread) return [Object.assign(row, {kind: "text"})];
        row.text = qsTr("Could not be read");
        if (!away) return [Object.assign(row, {kind: "action", help: qsTr("Tries it again."), run: () => store.ask("state", [])})];
        return [Object.assign(row, {kind: app?.canShow ? "away" : "text", away: qsTr("Open in Tsuki"), run: () => app.inTsuki("", () => store.manager.showSettings(""))})];
    }

    function build() {
        const rows = [], f = now;
        const section = (label, list) => { if (list.length) { rows.push({key: "head " + label, kind: "head", label: label}); for (const row of list) rows.push(row); } };
        section(qsTr("Video"), video());
        section(qsTr("Display and timing"), display());
        if (all) {
            section(qsTr("Timestamp pacing"), away ? tsukiRows.timing : timing());
            section(qsTr("Scaling and picture"), away ? tsukiRows.picture : scaling());
        }
        section(qsTr("Audio"), [
            pick("channels", qsTr("Speakers"), qsTr("The layout to ask the game PC for."), [[2, qsTr("Stereo")], [6, qsTr("5.1 surround")], [8, qsTr("7.1 surround")]]),
            flag("muteHost", qsTr("Mute the game PC while streaming"), qsTr("Restart a running game for this to take effect.")),
            flag("muteInactive", qsTr("Mute while Tsuki is in the background"), ""),
            ...(!all ? [] : away ? tsukiRows.sound : store.own.some(p => p.id === sound) ? plugin(sound) : switched(sound, "enabled"))
        ]);
        section(qsTr("Game PC"), [flag("optimize", qsTr("Optimize game settings for streaming"), qsTr("Lets the game PC change a game's settings to fit the stream."))]);
        section(qsTr("Mouse and keyboard"), [
            flag("absolute", qsTr("Mouse for desktops instead of games"), qsTr("Moves the pointer without capturing it. Doesn't work in most games.")),
            pick("grab", qsTr("Send system shortcuts to the game PC"), qsTr("Such as Alt+Tab and the Windows key."), [[0, qsTr("Off")], [1, qsTr("In full screen")], [2, qsTr("Always")]]),
            flag("trackpad", qsTr("Use a touchscreen as a trackpad"), qsTr("When off, touching moves the pointer there directly.")),
            flag("swapMouse", qsTr("Swap left and right mouse buttons"), ""),
            flag("reverse", qsTr("Reverse mouse scrolling"), "")
        ]);
        section(qsTr("Controllers"), [
            ...(all && app?.hasControllersPage ? [action("controllers", qsTr("Controller order"), app.isolated ? qsTr("Choose which controller is which player, turn one off, or share its touchpad and motion.") : qsTr("Choose which controller is which player, or turn one off."), () => app.go("controllers"))] : []),
            flag("swapPad", qsTr("Swap A/B and X/Y"), qsTr("For the button layout of Nintendo controllers. Also applies here.")),
            flag("padMouse", qsTr("Hold Start to control the mouse"), ""),
            flag("forcePad", qsTr("Always connect a controller"), qsTr("Games see a controller even when none is connected here.")),
            flag("background", qsTr("Use controllers while Tsuki is in the background"), ""),
            ...(!all ? [] : away ? tsukiRows.pads : switched(pads, "enabled").filter(row => !row.key.endsWith("/sandbox_shortcut")))
        ]);
        const measured = !all ? [] : away ? tsukiRows.graphs : switched(graphs, "enabled"), first = measured.findIndex(row => row.key === graphs + "/incoming_frametime");
        if (first > 0) measured.splice(first, 0, {key: "sub graphs", kind: "sub", label: qsTr("Graphs")});
        section(qsTr("Stats and graphs"), [
            flag("stats", qsTr("Show stats while streaming"), measured.length ? qsTr("The performance graphs show and hide along with them.") : qsTr("Ctrl+Alt+Shift+S or Select+L1+R1+X shows and hides them.")),
            ...measured,
            flag("overlay", qsTr("Tsuki's submit timing graph"), qsTr("F3 shows and hides it."))
        ]);
        if (scope.kind === "game") section(qsTr("This game"), [action("reset", qsTr("Use the PC's settings for everything"), qsTr("Removes all settings that are only for this game."),
            () => app.askReset(scope, () => drop()), {off: Object.keys(own).length ? "" : qsTr("Nothing is set")})]);
        if (!all) return rows;
        section(qsTr("In-stream menu"), away ? tsukiRows.menu : switched(menu, "enabled"));
        section(qsTr("Plugins"), unread());
        const languages = [["auto", qsTr("Automatic")]].concat(Array.from(preferences.languages || []).map(l => [l.key, l.label]));
        const sizes = [80, 90, 100, 110, 120, 130, 140, 150].map(size => [size, size + "%"]);
        section(qsTr("Interface"), [
            ...(app?.helper || app?.isolated ? [{key: "interface", kind: "pick", label: qsTr("Interface size"), help: qsTr("Makes text and buttons smaller or larger. At 100%, they fit the screen's size."), list: sizes, value: app.size, fallback: 100,
                text: app.size + "%", set: v => app.resize(v)}] : []),
            {key: "motion", kind: "flag", label: qsTr("Reduce interface motion"), help: "", value: reducedMotion, text: onOff(reducedMotion), set: v => { reducedMotion = v; backend.setReducedMotion(v); }},
            {key: "language", kind: "pick", label: qsTr("Language"), help: qsTr("For Tsuki's launcher and messages. The Gamepad UI is only in English."), list: languages, value: preferences.language,
                text: languages.find(l => l[0] === preferences.language)?.[1] || "", set: v => preferences.language = v},
            action("fullscreen", app?.isFullScreen ? qsTr("Leave full screen") : qsTr("Full screen"), qsTr("F11 does the same."), () => app.toggleFullScreen())
        ]);
        section(qsTr("Network"), [
            {key: "discover", kind: "flag", label: qsTr("Find PCs on the network"), help: "", value: discovers, text: onOff(discovers), set: v => { discovers = v; backend.setAutoDiscovery(v); if (v) app.scan(); }}
        ]);
        section(qsTr("Diagnostics"), [
            action("demo", qsTr("Play a test clip"), qsTr("Plays a short clip from this PC with your display settings and plugins. No game PC is needed."), () => app.playDemo()),
            ...(app?.isolated ? tools : [flag("tracing", qsTr("Record frame timing"), qsTr("Applies to the next stream. Uses disk space until it ends.")),
            action("export", qsTr("Export the latest recording"), qsTr("Makes a ZIP file. Look through it before sharing, since it contains connection details."), () => app.exportRecording()),
            action("folder", qsTr("Open the diagnostics folder"), "", () => { const url = backend.diagnosticsFolder(); if (!url?.toString() || !Qt.openUrlExternally(url)) note = qsTr("There is no diagnostics folder yet."); })])
        ]);
        const state = updates.stateName, web = done => note = done ? qsTr("Opened in the browser.") : qsTr("Could not open the browser.");
        section(qsTr("About"), [
            {key: "version", kind: "text", label: qsTr("Tsuki version"), help: "", text: updates.version},
            ...(app?.isolated ? switching("updates", qsTr("Updates"), qsTr("Launcher tools has them too, without leaving the Gamepad UI."), false) : [action("update", state === "Available" ? qsTr("Download update %1").arg(updates.pendingVersion) : state === "Checking" ? qsTr("Checking for updates...") : qsTr("Check for updates"),
                ({Current: qsTr("Tsuki is up to date."), Failed: qsTr("Could not check for updates."), Unconfigured: qsTr("This build of Tsuki has no place to look for updates.")})[state] || "",
                () => state === "Available" ? web(updates.openDownload()) : updates.check()),
            ...(state === "Available" ? [action("dismiss", qsTr("Dismiss this update"), "", () => updates.dismiss())] : []),
            {key: "prerelease", kind: "flag", label: qsTr("Tell me about test versions"), help: "", value: prereleases, text: onOff(prereleases), set: v => { prereleases = v; updates.notifyPrereleases = v; }},
            action("guide", qsTr("Setup guide"), qsTr("Opens in the browser."), () => web(updates.openSetupGuide())),
            action("community", qsTr("Community"), qsTr("Opens in the browser."), () => web(updates.openCommunity()))]),
            action("quit", qsTr("Exit Tsuki"), "", () => app.askExit())
        ]);
        return rows;
    }
}
