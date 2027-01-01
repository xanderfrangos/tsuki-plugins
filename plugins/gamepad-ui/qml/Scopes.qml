import QtQuick

// Settings for all PCs, for one PC and for one game. A PC or game only stands
// apart in the values that differ. What applies to all PCs is what Tsuki uses for
// a PC without saved settings, so its launcher sees the same. Settings per game
// are kept in a file of ours, since Tsuki had no place for them.
// In Tsuki's sandbox, Tsuki keeps those too. It saves one thing at a time and answers
// later, so there changes are held for a moment, and store() sends them together.
// A scope is {kind: "all"}, {kind: "pc", endpoint} or {kind: "game", endpoint, identity, id, name}.
QtObject {
    id: scopes
    required property var engine // a StreamOptions
    required property var helper
    required property var endpoints // () => every known PC
    property var games: ({})
    property bool canKeepGames: !!helper
    property var tsuki: null // in the sandbox, what saves them
    readonly property bool asks: !!tsuki
    onHelperChanged: if (!asks) games = helper ? helper.load("games") : {}
    onAsksChanged: games = {}
    property var held: ({}) // {endpoint: {key: value}}, with "" for all PCs
    property var heldGame: null // its scope, with its settings
    property var follow: null // what to do once all PCs are saved
    property double asked: 0 // when that was sent, in case there is never an answer
    property var sent: ({}) // {endpoint: true} without an answer yet
    readonly property bool waits: !!heldGame || Object.keys(held).length > 0
    readonly property bool settled: !waits && !Object.keys(sent).length && !tsuki?.busy
    readonly property Timer soon: Timer { interval: 300; onTriggered: scopes.store() }
    signal failed(string why)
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
        if (tsuki.busy || (follow && Date.now() - asked < 5000)) return soon.restart();
        soon.stop();
        const changes = held, game = heldGame;
        held = {}; heldGame = null;
        if (game) {
            const set = engine.patch(game.endpoint, Object.assign(engine.read(game.endpoint), game.settings));
            if (!(Object.keys(set).length ? tsuki.saveStream(game.endpoint, game.id, set) : tsuki.clearGame(game.endpoint, game.id))) failed(qsTr("Could not save this."));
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
    function saved(ep, ok) { // Tsuki's answer
        const left = Object.assign({}, sent); delete left[ep]; sent = left;
        if (ep) return;
        const then = follow; follow = null; if (ok && then) then();
    }
    function loaded(scope, set) { // what Tsuki has for a game
        const base = engine.read(scope.endpoint), to = engine.patched(scope.endpoint, set), own = {};
        for (const key of differ(to, base)) own[key] = to[key];
        games = {[scope.identity]: {[scope.id]: {name: scope.name, settings: own}}};
    }

    function forGame(identity, id) { return games[identity]?.[id]?.settings || {}; }
    function values(scope) {
        const base = read(scope.kind === "all" ? "" : scope.endpoint);
        return scope.kind === "game" ? Object.assign(base, forGame(scope.identity, scope.id)) : base;
    }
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
            const base = under(scope), set = Object.assign({}, forGame(scope.identity, scope.id));
            for (const key of changed) if (to[key] === base[key]) delete set[key]; else set[key] = to[key];
            const all = Object.assign({}, games), pc = Object.assign({}, all[scope.identity]);
            if (Object.keys(set).length) pc[scope.id] = {name: scope.name, settings: set}; else delete pc[scope.id];
            if (Object.keys(pc).length) all[scope.identity] = pc; else delete all[scope.identity];
            if (asks) { heldGame = Object.assign({settings: set}, scope); soon.restart(); } else if (!helper.save("games", all)) return false;
            games = all;
        }
        return true;
    }
    // From the in-stream menu: to the game if it has a value for this, else to the PC
    function keep(endpoint, identity, id, name, wants) {
        const own = forGame(identity, id), forPc = {}, forIt = {};
        for (const key in wants) (key in own ? forIt : forPc)[key] = wants[key];
        for (const [scope, set] of [[{kind: "pc", endpoint: endpoint}, forPc], [{kind: "game", endpoint: endpoint, identity: identity, id: id, name: name}, forIt]])
            if (Object.keys(set).length) save(scope, Object.assign(values(scope), set));
    }
}
