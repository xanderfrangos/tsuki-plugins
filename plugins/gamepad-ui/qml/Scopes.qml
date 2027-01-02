import QtQuick

// Settings for all PCs, for one PC and for one game. A PC or game only stands
// apart in the values that differ. What applies to all PCs is what Tsuki uses for
// a PC without saved settings, so its launcher sees the same. Tsuki also keeps the
// settings of a game, with or without its sandbox, and uses them whichever launcher
// starts it. Versions of Tsuki that can't do that leave them to a file of ours.
// Tsuki saves one game at a time, answers later and only listens while the window has
// the focus and nothing else runs. In its sandbox that goes for PCs too. So changes are
// held for a moment, and store() sends them together.
// A scope is {kind: "all"}, {kind: "pc", endpoint} or {kind: "game", endpoint, identity, id, name}.
QtObject {
    id: scopes
    required property var engine // a StreamOptions
    required property var helper
    required property var endpoints // () => every known PC
    property var games: ({}) // the values that were set for them, even if the PC has the same. From Tsuki, only the last one
    property bool canKeepGames: !!helper || !!tsuki
    property var tsuki: null // what saves a game's settings
    property bool asks: false // in the sandbox, where PCs' settings go through Tsuki too
    property bool ready: true // Tsuki listens
    onReadyChanged: if (ready) store()
    onHelperChanged: refill()
    onTsukiChanged: refill()
    function refill() { games = !tsuki && helper ? helper.load("games") : {}; }
    property var held: ({}) // {endpoint: {key: value}}, with "" for all PCs
    property var heldGame: null // its scope, with its settings
    property var sentGame: null // without an answer yet
    property var refusedGame: null // until the user decides
    property var follow: null // what to do once all PCs are saved
    property double asked: 0 // when that was sent, in case there is never an answer
    property var sent: ({}) // {endpoint: true} without an answer yet
    readonly property bool waits: !!heldGame || Object.keys(held).length > 0
    readonly property bool settled: !waits && !Object.keys(sent).length && !tsuki?.busy
    readonly property Timer soon: Timer { interval: 300; onTriggered: scopes.store() }
    signal failed(string why)
    signal refused(var game)
    function beneath(ep) { // held changes for all PCs, for one that had the same value
        const flat = engine.read(ep), all = ep ? held[""] : null;
        if (all) { const was = engine.read(""); for (const key in all) if (flat[key] === was[key]) flat[key] = all[key]; }
        return flat;
    }
    function read(ep) { return asks ? Object.assign(beneath(ep), held[ep]) : engine.read(ep); }
    function write(ep, to) {
        if (!asks) return engine.write(ep, to);
        const base = beneath(ep), all = Object.assign({}, held), set = {};
        for (const key of differ(to, base)) set[key] = to[key];
        if (Object.keys(set).length) all[ep] = set; else delete all[ep];
        held = all;
        soon.restart();
    }
    function send(ep, to) { if (!engine.write(ep, to)) return false; sent = Object.assign({}, sent, {[ep]: true}); return true; }
    function store() {
        if (!waits) return;
        if (!ready || tsuki.busy || (follow && Date.now() - asked < 5000)) return soon.restart();
        soon.stop();
        const changes = held, game = heldGame;
        held = {}; heldGame = null;
        if (game) {
            const set = engine.gamePatch(game.endpoint, game.settings);
            sentGame = game;
            if (!(Object.keys(set).length ? tsuki.saveStream(game.endpoint, game.id, set) : tsuki.clearGame(game.endpoint, game.id))) answered(false);
        }
        for (const ep in changes) if (ep) send(ep, Object.assign(engine.read(ep), changes[ep]));
        const all = changes[""];
        if (!all) return;
        const before = engine.read(""), had = endpoints().map(ep => [ep, engine.read(ep)]);
        follow = () => { for (const [ep, was] of had) {
            const now = engine.read(ep), want = Object.assign({}, now);
            for (const key in all) if (was[key] === before[key]) want[key] = all[key];
            if (differ(want, now).length) send(ep, want);
        } };
        asked = Date.now();
        if (!send("", Object.assign({}, before, all))) saved("", true);
    }
    function saved(ep, ok) { // Tsuki's answer about a PC
        const left = Object.assign({}, sent); delete left[ep]; sent = left;
        if (ep) return;
        const then = follow; follow = null; if (ok && then) then();
    }
    function answered(ok) { // and about a game
        const game = sentGame; sentGame = null;
        if (!game) return;
        if (ok) copied(game, true);
        else if (!game.quiet && !heldGame) { refusedGame = game; refused(game); } // what is held replaces this anyway
    }
    function retry() { heldGame = refusedGame; refusedGame = null; store(); }
    function discard() { refusedGame = null; }

    // What Tsuki has for a game. Returns true if it has to save that differently first, and be
    // asked again. "mend" is false if that was tried already.
    function loaded(scope, set, mend) {
        const old = copied(scope), none = !Object.keys(set).length;
        const own = engine.gameValues(scope.endpoint, old && none ? engine.gamePatch(scope.endpoint, old) : set);
        keep(scope, own);
        if (old && !none) copied(scope, true); // Tsuki's go first
        if (!mend || !ready || !((old && none) || engine.misread(set))) return false;
        heldGame = Object.assign({settings: own, quiet: true}, scope);
        store();
        return true;
    }
    // Settings from before Tsuki kept them, which we had in a file. They are copied once, or
    // they would come back after a reset. Returns the ones that still have to be.
    function copied(game, done) {
        if (asks || !tsuki || !helper) return null;
        const old = helper.load("games")[game.identity]?.[game.id]?.settings, all = old ? helper.load("copied") : {};
        if (!old || all[game.identity]?.[game.id]) return null;
        if (done) helper.save("copied", Object.assign({}, all, {[game.identity]: Object.assign({}, all[game.identity], {[game.id]: true})}));
        return old;
    }

    function keep(scope, set) {
        const all = tsuki ? {} : Object.assign({}, games), pc = Object.assign({}, all[scope.identity]);
        if (Object.keys(set).length) pc[scope.id] = {name: scope.name, settings: set}; else delete pc[scope.id];
        if (Object.keys(pc).length) all[scope.identity] = pc; else delete all[scope.identity];
        games = all;
        return all;
    }
    function own(scope) { return scope.kind === "game" ? games[scope.identity]?.[scope.id]?.settings || {} : {}; }
    function values(scope) { return Object.assign(read(scope.kind === "all" ? "" : scope.endpoint), own(scope)); }
    function under(scope) { return scope.kind === "all" ? null : read(scope.kind === "pc" ? "" : scope.endpoint); }
    function differ(a, b) { return Object.keys(a).filter(key => a[key] !== b[key]); }
    function save(scope, to) {
        const before = values(scope), changed = differ(to, before);
        if (!changed.length) return true;
        if (scope.kind === "pc") write(scope.endpoint, to);
        else if (scope.kind === "all") {
            const had = endpoints().map(ep => [ep, read(ep)]);
            write("", to);
            for (const [ep, was] of had) { // PCs that were set to the same value go along
                const now = read(ep), want = Object.assign({}, now);
                for (const key of changed) if (was[key] === before[key]) want[key] = to[key];
                if (differ(want, now).length) write(ep, want);
            }
        } else {
            const base = under(scope), set = Object.assign({}, own(scope));
            for (const key of changed) if (to[key] === base[key]) delete set[key]; else set[key] = to[key];
            return saveGame(scope, set);
        }
        return true;
    }
    function saveGame(scope, set) {
        const was = games, all = keep(scope, set);
        if (tsuki) { heldGame = Object.assign({settings: set}, scope); soon.restart(); }
        else if (!helper.save("games", all)) { games = was; return false; }
        return true;
    }
    function drop(scope, keys) { // what the PC has applies to the game again. Without keys, all of it
        const base = under(scope), set = {}, had = own(scope);
        if (keys) for (const key in had) if (!keys.includes(key)) set[key] = had[key];
        const want = Object.assign({}, base, set), fits = engine.inspect(want).flat; // some values limit others
        for (const key of differ(fits, want)) if (fits[key] === base[key]) delete set[key]; else set[key] = fits[key];
        return saveGame(scope, set);
    }
}
