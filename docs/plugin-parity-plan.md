# Bringing the Gamepad UI and stream plugins closer to Moonlight CUI

Review and implementation plan · 2027-01-01, revised the same day after checking it against the code · Windows and Linux

**Done:** in the sandbox, a game's saved settings can no longer be erased, the Gamepad UI's settings are honest, and Plugins is back on the toolbar. Next, use Tsuki's per-game settings in both modes. That needs a small fix in Tsuki first, or games set to Automatic bitrate stream at 8 Mbps. Nothing here changes the user's sandbox setting.

## Scope and delivery order

Use the fork to judge **how the supported features should work**, not as a checklist of features to bring back. The default experience must work without a keyboard, without changing isolation and without granting GPU or controller access just to get through setup.

**Out of scope:** downscaling options, independent blue-noise grain, higher-quality dithering modes, and new or restored performance graphs. [Commit `0909d22`](https://github.com/xanderfrangos/tsuki-plugins/commit/0909d22cbf32154b3464f32603c0984c9d0a7a57) deliberately removed nine debugging graphs and the pacing graphs page before `v0.1.0`. Keep those removals. Preserve existing picture controls and the 18 current graphs. These exclusions apply to the launcher, menu, manifests and upstream requests as well. See also [what was left out](#7-left-out-or-for-later).

| Order | Deliverable | Ready to merge when… |
|---|---|---|
| 1 | **Done:** stop erasing a game's settings (§2, first part) | Leaving a game's settings during a save and opening another game keeps both games' settings. |
| 2 | **Done:** honest settings rows and the Plugins button (§1) | A controller can reach every installed settings page; no sandbox control asks for the same value twice. |
| 3 | Automatic bitrate in Tsuki, then shared game profiles (§2) | The displayed game profile matches the next launch in both modes, including Automatic bitrate and after a failed save. |
| 4 | Menu feedback and controller sharing (§3) | Every edit says whether it is waiting, refused or saved; a stale request cannot trigger another reconnect. |
| 5 | Scaler messages and the paired switch (§4) | A user can tell why the scaler or pacing isn't working, and where to fix it. |
| – | Sound counter fix (§5) | Independent of the rest. |

Orders 1 and 2 don't need anything from Tsuki, so don't wait for §6 to ship them.

## What the comparison showed

- [Plugin changes since v0.1.0](https://github.com/xanderfrangos/tsuki-plugins/compare/v0.1.0...d84ff0b): use `6c7b7a4` as the interaction baseline, not as code to revert to. The tag already had inline plugin settings, controller ordering, per-game files, native live controls and 18 graphs. It predates the current isolation model. Keep the new brokered controls, software-friendly picture plan, TV/desktop style choice and pacing delegation.
- [Tsuki 1.0.8](https://github.com/Nonary/Tsuki/tree/5ec9850) and its [Streaming SDK](https://github.com/Nonary/Streaming-SDK/tree/cb1d07a) are the compatibility target. Tsuki's pinned revision matched `main` at review time. "Native" below means **the user already runs with isolation off**, not a prerequisite or an installation step.
- Compared [CUI `3d9f1f65`](https://github.com/xanderfrangos/moonlight-qt-cui/tree/3d9f1f65/app) directly with [Nonary `4970984f`](https://github.com/Nonary/moonlight-qt/tree/4970984f/app), particularly [preferences](https://github.com/xanderfrangos/moonlight-qt-cui/blob/3d9f1f65/app/settings/streamingpreferences.h), `gui`, `streaming/session.cpp`, audio and graph code. Both branches have TV/controller and game-profile work. Target CUI's particular layout, inheritance, shortcuts, and added controls, not a second implementation of every upstream feature. Keep Tsuki's VRR engine, timing HUD, PyroWave, pairing, calibration and device-specific haptics where possible.

| Area | Sandbox today | Native today | Next outcome |
|---|---|---|---|
| Gamepad UI | Settings and the Plugins page have one row for each plugin, which says what is saved and opens Tsuki's window. | Inline settings and plugin manager. | Done. |
| PC/game settings | Tsuki keeps game patches; one outstanding launcher action. | Helper keeps a separate `games.json`; Tsuki can still apply a patch. | One effective profile, even without the helper. |
| Controllers | Tsuki orders and hides pads; sharing is reviewed. | SDL handles order, identification, battery and reconnects. | Explain sharing vs identification. |
| Menu | Approved navigation, stats, selected live fields, end and reconnect requests. Says nothing when a request is refused. | Direct plugin edits; bitrate, V-Sync and VRR reconnect via Gamepad UI helper. | Show what was saved and when it takes effect. |
| Picture | `picture-effects` without a GPU grant **or** full scaler with a grant. | Full scaler available; small plan can also be installed instead. | Consistent enablement and clear reasons when it is off. |
| Timestamp Pacing | Selected policy wraps `core.vrr`; some display information unavailable. | Same policy, more display feedback. | Distinguish installed, selected and actually pacing. |
| Graphs / audio | Viewer measurements with permission; audio in its own worker. | Local timing exports and shared audio counters; same worker boundary. | Fix the sound counters; otherwise leave alone. |

## 1. Restore a controller-first settings path

**Done.** In the sandbox, [SettingsRows.qml](../plugins/gamepad-ui/qml/SettingsRows.qml) has one row for each plugin, and [TsukiPlugins.qml](../plugins/gamepad-ui/qml/TsukiPlugins.qml) is the Plugins page, also for plugins from others. `inTsuki()` in `Main.qml` waits for our saves and for Tsuki's two seconds before it opens a window. Without the sandbox, the settings of plugins are read again after each stream. The launcher starts in the real sandbox on Windows, but opening Tsuki's windows from it was only tried with the made-up Tsuki from the tests, and nothing on the Deck. What follows is how it was before, and the plan for it.

[Main.qml](../plugins/gamepad-ui/qml/Main.qml) hides Plugins when `isolated`. [SettingsRows.qml](../plugins/gamepad-ui/qml/SettingsRows.qml) still builds ordinary toggles, pickers and numbers for our plugins. [PluginStore.set](../plugins/gamepad-ui/qml/PluginStore.qml) redirects the **write** to `showSettings(id)`. Three things go wrong:

- A user can type a number or choose a value only to have to enter it again in Tsuki's window.
- The combined scaler switch asks for two editors. Tsuki allows one such request per two seconds and ignores the second, so **the frame copy half can't be changed from there at all**.
- Pages of plugins other than ours have no entry anywhere.

Tsuki's window already works with a controller and opens on the requested plugin, so handing over to it is enough for a couch. It doesn't jump to a single setting.

**Use the same settings model but choose the interaction before rendering the row.** Prefer `launcherPreferences.restrictedScene` over inferring isolation from an empty diagnostics directory. Check for each optional API independently. Never interpret an absent API or empty list as permission to write.

| User action | Sandbox | Native |
|---|---|---|
| Open Plugins | Show installed core feature groups from `providers` and `settingsPages`, including other providers with pages. | Keep [PluginsPage.qml](../plugins/gamepad-ui/qml/PluginsPage.qml), choices, repositories and update review pins. Add the same feature shortcuts. |
| Settings → Audio → Audio Buffer | Show **Automatic · Change in Tsuki ›**. A opens `backend.plugins.showSettings(id)` once. B returns from the editor to the same row. | A edits the value here; left/right and reset work as before. |
| Configure GPU, shader files, provider choices or repositories | **Switch to Tsuki → Plugins** via `backend.plugins.openBuiltIn(true)`. Explain before switching: this replaces the scene for this run, unlike the editor. | Use `manager.choices` and `choose` for conflicts. Otherwise give precise setup directions. |
| Diagnostics / updates | Show Launcher tools: **Start+Back+Y / F9**. `openBuiltIn(false)` switches to Updates. Replace the dead browser action in Help. | Keep existing update, browser and recording actions. |

Implementation details:

1. Group by feature, not library role. Put timing by V-Sync/VRR, picture by video, buffer by speakers, shortcut by menu, graphs by stats. In isolation use one summary/action per provider, with optional read-only details, **not** 18 graph toggles opening the same page. Give the scaler's two halves separate rows there, since each needs a request. Keep unrelated stream settings editable. Show only `sandbox_shortcut` in isolation and `shortcut` in native mode; explain which page owns it. Mark plugin settings **All games** even when linked from a PC or game.
2. Use the existing keyed [SettingsPage](../plugins/gamepad-ui/qml/SettingsPage.qml) list. Handoff rows have no local picker, numeric entry, directional edit or reset. Remember the key, scroll and focus; apply the host's `changed` snapshot after an edit or cancel. `showSettings` is a request, not a success receipt. Provide **Ctrl+Shift+P** (editor) and **F10** (switch/recovery) fallbacks. Don't switch scenes with pending edits.
3. In isolation `installed`, `available`, `choices` and `repositories` are deliberately empty. Don't display "No plugins installed", infer an active provider from `enabled`, or assert a GPU/file grant. The **only** writable page is the one the active packaged scene declares under `launcher-ui/1`; ours declares none. If adding launcher-only preferences later, use that revision, coalesce edits and observe the 500 ms host limit. Never mirror provider settings there.
4. Native: preserve full override sets, default removal and revision checks. Refresh manager `state` after playback and external edits, once pending writes settle. `load()` currently skips a loaded manager, and `refresh()` only reloads Linux replacement files. A stale or failed save must reconcile with authoritative state before offering retry. Keep `OwnParts` restricted to actual replacement builds. Don't treat a missing Qt helper as isolation.

### Example: settings from the couch

The summary below is illustrative. Build each row from the current page metadata; never use the example values as defaults. In the sandbox, the right arrow means **open the trusted editor**, not that left/right changes the value.

```text
Settings for all PCs
  Display and timing
    Timestamp Pacing       On · Light                  Change in Tsuki ›
    Pacing provider        Check selection             Switch to Tsuki ›
  Audio
    Speakers                                           ‹ Stereo ›
    Audio Buffer           Automatic                   Change in Tsuki ›
  Stats and graphs
    Show stats             Off                         [toggle]
    Performance Graphs     Text and graphs · Right     Change in Tsuki ›
```

For each row, keep four facts separate: **saved value**, **where it can be changed**, **whether the provider is selected**, and **when the change applies**. For example, "On · Light" describes a saved preference, not evidence that Timestamp Pacing is active. Display "Selection unknown" when the host does not expose it. Only show a blocking warning for a confirmed problem.

- If the manager is still loading, keep stream controls usable and show a loading placeholder for plugin settings. If the read failed, offer the trusted editor or a native refresh, not a list of assumed defaults.
- If a settings page is invalid, identify the provider and explain that defaults are being shown. Don't overwrite it through a summary control. If a key has an unsupported type, do not render an integer input for it.
- For third-party providers, render the host's plain-text labels and group by provider. Reserve special layout and paired behavior for known IDs, never a name substring. Preserve a route to all available provider settings even when the main settings list hides dependent rows.

**Acceptance:** navigate to buffer, graphs, both scaler halves and pacing without a keyboard. In isolation each Select opens exactly the requested page, no peer `save-settings` is sent, and cancel leaves the old value. Native edits stay inline, including after a stream changes the same value. Cover missing pages, invalid config, immediate rejection, presses within two seconds of each other, and focus when the selected row disappears.

Evidence: Tsuki [worker bridge](https://github.com/Nonary/Tsuki/blob/5ec9850/ui/windows/isolated/workerbridge.h), [host checks](https://github.com/Nonary/Tsuki/blob/5ec9850/ui/windows/isolated/hostbridge.h), [settings window](https://github.com/Nonary/Tsuki/blob/5ec9850/ui/windows/PluginSettingsWindow.qml), [scene switch](https://github.com/Nonary/Tsuki/blob/5ec9850/ui/windows/main.cpp) and [plugin protocol](https://github.com/Nonary/Tsuki/blob/5ec9850/docs/plugin-protocol.md). A genuinely inline sandbox editor for **other** providers needs Tsuki support; see §6.

## 2. Keep game settings safe, then share them

### Done: stop erasing a game's settings

In the sandbox, [Scopes.qml](../plugins/gamepad-ui/qml/Scopes.qml) holds a change until Tsuki is free. If another game was loaded in that time, `loaded()` replaced the list of games that `store()` still needed. `store()` then found no settings for the first game and sent `clearGame`. A game opened while Tsuki was busy, or that Tsuki couldn't read, also looked as if it had no settings, and the next change replaced them.

Reproduced with the made-up Tsuki from the launcher's tests: game 2 had 30 Mbps and V-Sync off. After a change to it, a second change during the save, and then opening the settings of game 3, all settings of game 2 were gone. It takes fast presses, but it loses data.

Now `heldGame` has the changed values, and the next game is only loaded once those are saved. If Tsuki can't read a game's settings, they don't open. `test_sandbox_games_keep_their_settings` covers this.

### Needed in Tsuki first: Automatic bitrate for one game

A game patch with `kbps: 0` means Automatic. Tsuki then [removes the bitrate](https://github.com/Nonary/Streaming-SDK/blob/cb1d07a/client/qt/streamsettings.h#L150) from the start options, and the stream [falls back to 8 Mbps](https://github.com/Nonary/Streaming-SDK/blob/cb1d07a/runtime/native/core-builtin/session.rs#L69) instead of the recommended rate that our launcher shows. This was read from the code, not measured in a stream. Two ways lead there:

- The PC has a fixed bitrate and the game is set to Automatic. This affects the sandbox today. In native mode the helper's settings avoid it, so **sharing profiles without this fix would bring the problem to native mode**.
- The user picks Automatic in the in-stream menu in the sandbox, which saves `kbps: 0` for that game.

The SDK has a callback for exactly this, [`automaticRate`](https://github.com/Nonary/Streaming-SDK/blob/cb1d07a/client/qt/README.md), but Tsuki's [viewerhost.h](https://github.com/Nonary/Tsuki/blob/5ec9850/ui/windows/viewerhost.h) doesn't set it. It should return the same rate as `BitrateIntent.qml`. If a Tsuki with this fix isn't out when the rest of §2 is ready, don't offer Automatic for a game whose PC has a fixed bitrate, and leave it out of the sandbox menu's bitrate list.

### Then: one profile for both modes

`Main.qml` gates `backend.actions` on isolation. But Tsuki [also wires the broker for native scenes](https://github.com/Nonary/Tsuki/blob/5ec9850/ui/windows/main.cpp), and [prepareStream](https://github.com/Nonary/Tsuki/blob/5ec9850/ui/windows/clientbridge.h) applies stored game overrides to the arguments from **either** launcher. For example, a saved 30 Mbps game override can supersede 50 Mbps from the native helper. A menu reconnect can appear to undo the change.

- Separate `hasGameActions` from scene isolation, controller input and PC/default save behavior. Prefer v1 `loadStream`, `saveStream` and `clearGame` for authenticated games in both modes. Keep native synchronous PC/default writes and existing sandbox staging unless deliberately migrated. Do not simply remove `isolated &&` from `canAsk`: that would also redirect controller and stream logic.
- In `Scopes.qml` and [StreamOptions.qml](../plugins/gamepad-ui/qml/StreamOptions.qml), keep the explicit game patch as well as effective values. PC/default writes merge; game writes **replace** overrides. Preserve untouched keys, grouped resolution/FPS and the full VRR tuple, including legacy frame units. Reset one group without erasing siblings; clear only the last override. Don't flatten an explicit override just because the parent temporarily matches. Keep the tag's matching-value propagation for PCs until Tsuki supplies explicit inheritance metadata.
- Serialize actions and track endpoint, library identity, app and generation. Today playing goes on if a read fails, and `heldGame` holds only one scope. Wait for saves before changing scope, playing, resuming or closing. Use returned profile/overrides even on rejection when available. Discard stale replies; offer retry rather than overwriting an unread game. Respect the focused-window requirement for writes when returning from a stream. Do not poll the whole library for badges.
- Add CUI's custom-settings badge for known overrides, a clear inheritance label and **Reset this game**. Unknown is not "inherits". Keep menu changes scoped visibly: sandbox reconnect patches save to the game; native `keep()` currently writes an existing game key or the PC. Prefer explicit game scope for reconnect changes across modes, with a clear reset. Never change global plugin configuration to simulate per-game plugin settings.
- **Old settings in `games.json`:** in native mode, when a game's settings are first needed and Tsuki has none for it, save the old ones to Tsuki and read them back. If Tsuki has any, keep those. Don't show a preview, and leave `games.json` as it is. Remember which games were copied in a second small file of the helper, so that **Reset this game** doesn't bring the old values back. Skip the older `moonlight-7` folder: only `v0.1.0` used it, and `v0.1.1` replaced that within hours. Retain helper fallback only where the API is absent, not when Tsuki rejects a write.

### Save rules

| Situation | Required behavior |
|---|---|
| Open a game while another action is busy | Queue the intent, not the write. Verify the current authenticated library and game before loading. Do not start editing against an empty patch. |
| Edit twice during a save | Keep the second edit separate. Apply the first receipt to the saved baseline; recompute the remaining changes, preserving the newer input. |
| Back → Play immediately | Finish the pending save and verify its result before launching. On failure keep the draft visible; offer Retry or Discard and use saved values. Never claim a save just because a method returned `true`. |
| Controller disconnect or close during a prompt | Let Tsuki decide the outstanding request. Avoid issuing a second one. On return, read current state rather than replaying the request. |
| Helper has 50 Mbps, Tsuki has 30 Mbps | Show and use 30 Mbps. The old value stays in `games.json`, unused. |
| Helper has 50 Mbps, Tsuki has nothing | Copy it to Tsuki once, read back 50 Mbps, and use that. |
| "Use PC setting" on bitrate | Remove the game's bitrate override, not its codec or resolution. A later PC bitrate change must reach that game. "Automatic" is a separate choice from inheriting a manual PC bitrate, and streams at the recommended rate that is shown. |

Do not read helper files from the isolated scene. If the helper is missing, the brokered game editor still works on a supported host. Native controller identification and the current helper-based menu reconnect remain separate capabilities; this change alone does not restore those without the helper.

**Acceptance:** change a game, switch mode, start from both launchers and compare final stream arguments. Cover two games with the same app ID on different PCs, immediate Back → Play, busy/denied saves, no helper, returned menu edits, a 30/50 Mbps conflict, a reset after copying old settings, and Automatic for a game on a PC with a fixed bitrate. Use [launcher action semantics](https://github.com/Nonary/Streaming-SDK/blob/cb1d07a/client/qt/README.md#launcher-actions) and Tsuki's `test_launcher_actions.cpp` as the reference.

## 3. Make the in-stream menu predictable

### Live edits and reconnects

- [Viewer::result](../common/viewer.h) currently discards `ACTION` replies. Track one correlated review at a time. Show pending, refused, timed out, saved but not confirmed live, or applied. Refresh on stale handles; never replay end/disconnect/reconnect or silently queue duplicate confirmations. Clear obsolete fields/profile and close stale submenus on revocation. Keep keyboard/disconnect escape paths when no launcher reviewer is available.
- **While Tsuki asks the user about a change, it doesn't call the menu.** So in the sandbox the menu gets no controller presses until the question is answered or 30 seconds pass. Back with a controller can't work in that time, and the menu shouldn't suggest it does. Keyboard, mouse and touch reach the menu another way, so keep Back working for those.
- After a quarter second without a call, Tsuki also stops holding controllers back for the menu. Normally its question has the focus by then, and the game gets nothing anyway. **Check on the Deck in Game Mode** that the question really takes the focus. If it doesn't, presses could reach the game while the menu is still on screen.
- Expose the existing Timestamp Pacing smoothing choice through the menu's `viewer_fields` and [pages.h](../plugins/controllers/pages.h) where published. Keep the current picture options unchanged. Respect the 16-field budget, types, bounds, choices and current handle/revision. Omit ambiguous matches. Keep worker-only audio and provider selection next-stream only.
- Native gap: the menu looks up `SCALER` and `TIMESTAMP` but not the `picture-effects` plan. Verify a supported native plan refresh path before exposing edits; changing a local value alone need not refresh Tsuki's cached plan. Otherwise show **Next stream**. Surface [background save](../common/background.h) failures separately from live success. Tie helper answers to one launch, discard stale answers and resume only the same verified game after a successful save.
- Don't fabricate a VRR profile: `stream.read` gives a boolean, not the six values required for a preserving reconnect. Tsuki's Stream controls can change VRR, so point there.

| Event | Feedback | Follow-up |
|---|---|---|
| User selects a live setting | "Waiting for Tsuki…" | Keep the current value until there is a receipt. Block duplicate submissions. |
| `saved` and `confirmed_live` | "Applied and saved" | Update from the next fresh snapshot. |
| `saved` without live confirmation | "Saved. May take effect next stream." | Don't ask again or treat a queued pacing change as a failure. |
| Denied, stale, or busy | "Not changed" if rejected; otherwise "Couldn't confirm the change" | Refresh. Require a new user gesture for any new request. |
| Native live edit succeeds but persistence fails | "Applied for this stream only" | Keep the live value visible. Offer a manual save when the manager is available. |
| Reconnect accepted | "Reconnecting to this game…" | Only the launcher can report that the new stream started. Do not send a second start or silently launch a different game. |

### Controllers and sharing

- In [source.h](../plugins/controllers/source.h) pass `STREAMING_OPEN_ISOLATED` from open through to `Controllers`, rather than relying on the worker filename where a flag exists. Keep [sandboxed()](../common/sandbox.h) for contexts without open information. Keep `viewer/1` sandbox-only.
- Keep the Start+Y press in [knock.h](../plugins/controllers/knock.h). Tsuki [already turns it into a menu request](https://github.com/Nonary/Streaming-SDK/blob/cb1d07a/runtime/viewer.md) for the same plugin file and keeps it from the game.
- Keep the native controller/menu library together. Preserve per-device order, return-to-slot and input suppression through release. Explain the DualSense trade-off before enabling the source; offer the stock controller path without implying the menu's controller features survive unchanged.
- [SharedPads.qml](../plugins/gamepad-ui/qml/SharedPads.qml) already asks for a new list when a controller connects or disconnects, and says when a save fails. Still missing: label **Share** apart from **Identify**, explain controllers that can't share, allow a manual refresh, and say so when a new list discards unsaved changes. Point to **Start+Back+X / Ctrl+Alt+Shift+I** during playback for Tsuki's battery/model/identify panel, which also has Guide, gamepad mouse, VRR and temporary sharing. Close our menu first. Preserve native helper identification and battery display.

**Acceptance:** run with and without a launcher reviewer, try Approve, Decline, missing reply and permission withdrawal, then repeat with the menu or companion provider disabled. A held shortcut produces at most one request until release. Closing the menu restores control; declining an edit leaves the stream usable. Cover keyboard, touch, mouse, swapped face buttons and two controllers independently.

Reference: [viewer requests, navigation and grants](https://github.com/Nonary/Streaming-SDK/blob/cb1d07a/runtime/viewer.md), [when the menu is called](https://github.com/Nonary/Streaming-SDK/blob/cb1d07a/runtime/src/session/wire.rs#L619), [input routing](https://github.com/Nonary/Streaming-SDK/blob/cb1d07a/runtime/src/input.rs).

## 4. Say why the scaler or pacing isn't working

- **Scaler without a graphics card:** in the sandbox, the scaler steps aside until the user picks a card. Today the log, `install.ps1` and the help text in Tsuki's window say so, but our launcher doesn't. Say it next to the scaler there too, with the way to Tsuki's "GPU for custom shaders". The launcher can't see whether a card was picked, so word it as a requirement, not as an error. Never grant GPU access automatically.
- **Scaler pair:** treat the scaler and its frame copy as one native switch **everywhere**, including Plugins → Installed. Detect missing halves, mixed enablement and conflicts with FSR Frame Smoothing. Confirm both writes and report partial failure; don't blindly undo a concurrent edit. In isolation the two halves have separate rows (§1).
- **LS1** requires SDR and the user's copy of Lossless Scaling. Distinguish the GPU grant from shader files needing reapproval after updates. Never store or ship those shaders.
- **Pacing:** Tsuki uses neither pacing plugin until the user picks one. In native UI surface `choices.needed` next to timing, not just under Plugins. In isolation link to Tsuki's Plugins page to check selection. The `pacing` switch is not provider selection. On Linux, `SettingsRows.paces` currently forces pacing arguments from configuration alone; don't override the user's request for an unselected provider.

**Acceptance:** with a missing half, a mixed pair, no graphics card and no pacing choice, the launcher names the problem and where to fix it, and nothing is changed without the user.

## 5. Sound counters

Native `listen()` in [measure.h](../plugins/graphs/measure.h) subtracts unsigned counters, so a counter that starts over gives a huge number of gaps. The sandbox path already guards against that. A new session also keeps the old counters and read position, because `fresh()` doesn't clear them.

Take a new baseline when a counter goes down, and clear both on a new session. With 12 underruns, a reopen at 0 and then 1, the graph shows no spike, and only the last one counts. Preserve saved keys, defaults, positions, styles and the text-only option.

Everything else in the graphs, timing, sound and picture code stays as it is until something is seen to be wrong. If it is, these are likely places:

- Old sound or pacing values that stay on screen after permission is withdrawn, since `haveBuffer` is never cleared during a stream.
- Pacing details that arrive late, twice or out of order, and drops counted across a gap in the reports.
- Stats and graphs getting out of step when toggled from keyboard, controller and menu.
- The sound buffer after a device is unplugged and opened again. Log only to stderr there.
- Defaults in [core_vrr.h](../plugins/timestamp-pacing/core_vrr.h) and the Linux symbols that are passed on, whenever Tsuki is updated. Tsuki's VRR flag and CUI's VRR pacing algorithm are not equivalent.

Do not request additional permissions or collect new telemetry for any of these.

## 6. Requests for Tsuki

**Needed for §2:** set `automaticRate`, so that Automatic bitrate for one game gives the recommended rate. Any launcher or menu that saves Automatic for a game runs into this, not only ours.

**Useful, but nothing waits for them:**

1. Let `showSettings` jump to one setting, and tell the scene when the editor was closed, saved or canceled. The editor already opens on the right plugin and works with a controller. A read-only list of active claims and GPU/resource readiness (no paths) would also prevent bad setup advice. Tsuki must keep ownership of validation, approval and persistence.
2. Keep calling the menu, or at least pass on Back, while a question is open (§3).
3. Expose a preserve-existing VRR toggle, effective bitrate limits and active effect/scale/LS1 readiness through approved viewer fields. Consider an authenticated-library override summary for reliable badges without one request per game.
4. Longer term: a supported way to avoid the original-frame copy for the existing scaler, display feedback where missing, and verified decoder/host support for CUI's **Intra Refresh**. The [extended RTSP path](https://github.com/Nonary/Streaming-SDK/blob/cb1d07a/runtime/src/session/extended/rtsp.rs) currently requests zero. **Force Vulkan** is a viewer selection, not a draw-plugin switch. These are not solved by disabling isolation.

## 7. Left out or for later

| What | Why |
|---|---|
| `STREAMING_PAD_REQUEST_MENU` instead of the Start+Y press | Tsuki already treats our press as the same request. Users would notice nothing, and the shortcuts would need testing again. |
| Moving the scaler to `liveSettings` and `streaming_apply_setting_v1` | Live changes already reach the scaler in the sandbox the old way. Do it when Tsuki drops that. |
| Import of old game settings with a preview and backup | A one-time copy of games that Tsuki has nothing for does the job (§2). |
| Install script for Linux, curated archives, and switching between `picture-effects` and the scaler with a preview and rollback | A separate project. `install.ps1` already keeps an existing choice and explains how to switch. |
| Window preferences, "Use current display resolution" and other TV polish | For later. Nothing in this plan depends on them. |

## Verification and release gate

- **Review baseline:** 19/19 selected CTest entries passed on the existing Windows `build/new-5ec9850` build, including launcher with/without helper, sizes, menu, virtual controllers, graphs, audio buffer, timestamp, picture plan and scaler recipe. This was not a clean rebuild, a GPU benchmark or a real stream. No Linux, hardware, installer or live permission-flow results are implied.
- **Revision:** the erased settings were reproduced in a scratch copy of the launcher's tests. The other findings come from reading the code of both repositories. The comparison with CUI wasn't repeated, and nothing was tried in a real stream or on the Deck.
- Extend `tst_gamepad.qml`, `MockPlugins.qml` and `Mocks.qml` to model non-writable peer pages, delayed receipts, native actions and host-pushed changes. Exercise the packed RCC with Tsuki's `ui/windows/tests/gamepad_launcher.pro` and the actual trusted editor; mock tests alone cannot verify focus handoff or approvals.
- Before release, rebuild against the pinned submodules. Run full `ctest --test-dir build --output-on-failure` on Windows and Linux, [test.ps1](../test.ps1) with `-Play` on a disposable Windows copy, and Linux launcher/provider checks. Cover stock and Gamepad UI, helper absent/present, sandbox denied/approved with and without GPU, and native. Use process-only sandbox overrides in tests. The demo clip does not establish real GPU-grant or session-hook behavior.
- **Couch test:** after installing and choosing providers, use only a controller to find and change a buffer value, reset a game override, order two pads, start, open the menu, toggle stats, decline then approve an edit, reconnect, disconnect without ending the game, and verify the next launch. Do this on the Deck in Game Mode too, and leave one of Tsuki's questions open for a while. Repeat after denying permissions and removing a companion plugin. Pass if users always have a way back, no unintended game input is sent, and saved, live and unavailable settings are distinguishable.
