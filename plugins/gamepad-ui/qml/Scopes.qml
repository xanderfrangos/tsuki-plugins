import QtQuick

// Settings for all PCs, for one PC and for one game. A PC or game only stands
// apart in the values that differ. What applies to all PCs is what Tsuki uses for
// a PC without saved settings, so its launcher sees the same. Settings per game
// are kept in a file of ours, since Tsuki has no place for them.
// A scope is {kind: "all"}, {kind: "pc", endpoint} or {kind: "game", endpoint, identity, id, name}.
QtObject {
    id: scopes
    required property var engine // a StreamOptions
    required property var helper
    required property var endpoints // () => every known PC
    property var games: ({})
    readonly property bool canKeepGames: !!helper
    onHelperChanged: games = helper ? helper.load("games") : {}

    function forGame(identity, id) { return games[identity]?.[id]?.settings || {}; }
    function values(scope) {
        const base = engine.read(scope.kind === "all" ? "" : scope.endpoint);
        return scope.kind === "game" ? Object.assign(base, forGame(scope.identity, scope.id)) : base;
    }
    function under(scope) { return scope.kind === "all" ? null : engine.read(scope.kind === "pc" ? "" : scope.endpoint); }
    function differ(a, b) { return Object.keys(a).filter(key => a[key] !== b[key]); }
    function save(scope, to) {
        const before = values(scope), changed = differ(to, before);
        if (!changed.length) return true;
        if (scope.kind === "pc") engine.write(scope.endpoint, to);
        else if (scope.kind === "all") {
            const had = endpoints().map(ep => [ep, engine.read(ep)]);
            engine.write("", to);
            for (const [ep, was] of had) { // PCs that were set to the same value go along
                const now = engine.read(ep), want = Object.assign({}, now);
                for (const key of changed) if (was[key] === before[key]) want[key] = to[key];
                if (differ(want, now).length) engine.write(ep, want);
            }
        } else {
            const base = under(scope), set = Object.assign({}, forGame(scope.identity, scope.id));
            for (const key of changed) if (to[key] === base[key]) delete set[key]; else set[key] = to[key];
            const all = Object.assign({}, games), pc = Object.assign({}, all[scope.identity]);
            if (Object.keys(set).length) pc[scope.id] = {name: scope.name, settings: set}; else delete pc[scope.id];
            if (Object.keys(pc).length) all[scope.identity] = pc; else delete all[scope.identity];
            if (!helper.save("games", all)) return false;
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
