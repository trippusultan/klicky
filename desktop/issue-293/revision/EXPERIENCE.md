# Klicky desktop window · experience proposal

## Revision for #293

- **Output and engine status.** If the engine cannot be reached, Home labels the previous endpoint as last confirmed and says its current availability is unknown. If a device disappears, Home offers **Choose output** and **Retry output** in one place. Pause remains independent. Successfully recovering the output preserves Pause.
- **Pending and failed changes.** Select an output to see its pending state. In Settings → Try a state, enable **Reject the next output change** to see the existing confirmed output survive a failed choice. An ambiguous native timeout should refresh engine status before offering another write.
- **Preview.** Both controls use the displayed volume, including mute. This browser concept plays its bundled sample on the browser's output and labels that limitation. For the first native version, the proposal is to preview through the selected Klicky output at the displayed volume without starting the engine or requesting keyboard access. If that output is unavailable, offer explicit recovery. Selecting an alternate route for preview needs an explicit user choice.
- **Import conflicts.** Import the sample folder twice, or change its proposed name to Oreo. Confirmation stays unavailable until a different name is chosen. A native import should protect existing pack IDs and directories with commit-time collision checks. The prototype stores sample entries in memory and leaves every file untouched.
- **Window lifecycle.** **Close window** leaves the engine and login startup as they were. **Pause** silences keyboard sounds for the current session and preserves previews, selection and startup. **Stop engine** waits for confirmed exit and leaves the window open. **Quit Klicky** stops the engine before closing its window or helper. If exit fails, retain the window and show the error. Neither Stop nor Quit changes login startup.
- **Delivery order.** Windows is the proposed first native platform, with Linux following early. The Tauri and Qt Quick comparison and native implementation stay on hold until the revised experience and first-version scope are agreed.

Issue #293 is a planning issue. This package is for reviewing the experience and agreeing the first-version scope. Open `index.html` in a browser to try the concept offline. **First launch** restarts the setup walkthrough, and **Settings → Try a state** exposes the failure cases. The theme button switches between light and dark. The bundled Klicky samples play locally. The engine, permissions, import confirmation, startup and update service use fixtures.

## The first session

1. Open the window. Preview a pack before granting keyboard access. Grant only the platform permissions needed for sounds while typing.
2. Browse the library, listen, and select a pack. Selecting a pack preserves Pause. Use Home to choose the output and set the volume.
3. Close the window. In the native app, the engine continues to run. Pause and Stop remain explicit controls. Closing the window does not change the login-startup setting.

The main window uses one selected-pack panel, a playback control column and a compact list of nearby choices. Library rows keep Preview separate from Use pack. The title and text in each playback state remain readable without colour. The layout stacks rather than shrinking the controls at narrower window sizes. The artwork and included samples are from the Klicky repository. Nunito is bundled with its OFL.

| Surface | Layout sketch | Main action |
| --- | --- | --- |
| First launch | Setup dialog over Home → permission readiness → library | Preview immediately or continue to setup |
| Home | Selected pack and sample on the left, playback and output on the right, alternate packs below | Pause or resume with the confirmed state in view |
| Library | Search and folder tools above a scrollable pack list | Preview a row, then select it independently |
| Settings | Keyboard access and startup first, updates and diagnostics below | Inspect readiness or request an explicit check |
| Compact window | Navigation above the header, then the selected pack, playback controls and alternatives in reading order | Keep every control reachable by tab and scroll |

| State | What the window shows and does |
| --- | --- |
| Playing / paused / muted | Three distinct labels. Pause preserves volume and output. Zero volume shows Muted while playback is enabled. |
| Stopped | Saved settings can be shown as preferences. Start is deliberate. Preview still works. |
| Loading or unreachable | Show the pending or unavailable status. Refresh the confirmed state before retrying a timed-out write. |
| Permission needed | Explain the platform step and recheck readiness after returning. Leave local previews available. |
| Output unavailable | Keep the selected policy visible, distinguish it from the active stream, and offer system default or retry. Keep manual Pause set during recovery. |
| Empty library search or bad pack | Keep the query editable and explain which input needs changing. Validate before import. Never overwrite an existing pack implicitly. |
| Failed command or update | Keep the last confirmed state, describe the failed operation, and make retry explicit. |

## Proposed platform matrix

| Surface | Windows | macOS | Linux |
| --- | --- | --- | --- |
| Main window | Independent of startup, shortcuts and window semantics follow Windows conventions | Separate Show Window and Quit actions, support VoiceOver and native window shortcuts | Optional package, qualify Wayland and X11 window behavior |
| Input readiness | Use engine-reported readiness, no permission prompts borrowed from another OS | Explain Input Monitoring and recheck after System Settings | Explain the installed package’s supported input setup. Never auto-add groups or change device permissions. |
| Output | WASAPI device IDs | Core Audio device UIDs | Use the available backend and capability flags. No generic promise for unsupported routing. |
| Startup and updates | Use existing startup settings and distribution channel | Existing startup and installer/channel guidance | Existing service or package integration. Package manager guidance remains read-only. |

All three platforms are design targets. Browsing and importing valid local packs belongs in the first app. A guided pack creator needs a separate scope for recording, conversion and mapping. Favorites, detailed mapping, marketplace, accounts and cloud sync can wait.

For a later creator design, start with a name and source/provenance step, then verify the recording and required sounds, preview, and confirm a new folder. Resolve supported formats, what happens when a sound is missing, and conflict handling before implementing that flow.

## Native framework decision

Start the spike with **Tauri 2 and Qt Quick**. Use the same small vertical slice on each, with a playback read, one confirmed write, a local sample and the screen-reader focus path. Tauri offers a Rust host and platform webviews, which makes the browser concept easy to carry forward and creates a cross-webview qualification task. Qt Quick offers native Qt accessibility support and fits the team's QML experience. Establish redistribution obligations and optional package size before choosing it. Use Electron as a reference if neither candidate meets accessibility and packaging requirements. Pick the framework from the measurements below and approve the decision before product implementation. [Tauri prerequisites](https://v2.tauri.app/start/prerequisites/) · [Qt Quick accessibility](https://doc.qt.io/qt-6/accessible-qtquick.html) · [Electron process model](https://www.electronjs.org/docs/latest/tutorial/process-model)

### Proposed measurement budgets

These are decision thresholds, not results. First capture the same-machine baseline with the released engine and existing desktop helper running. Then run each candidate independently on Windows, macOS and Linux with the same release, data and output. Record OS, hardware, UI toolkit/runtime and the packaging mode.

| Measure | Initial threshold | Measurement |
| --- | --- | --- |
| Cold open to usable Home | p95 under 1.5 s | 20 cold launches per platform. Stop the window between runs; start the timer before launch and stop after a visible, keyboard-operable Home. Record disconnected state separately. |
| Idle CPU delta | under 0.5 percentage points of one logical core | Sample window and child process CPU for 120 s after settling. Separate visible from window closed. |
| Incremental idle memory | at most 100 MiB | Measure private/unique memory for the process tree and compare to the engine/helper baseline on each OS. |
| Closed window | no persistent UI process required | Verify engine, CLI and helpers continue without it. No headless startup cost or mandatory GUI dependency. |
| Optional install footprint | report download and installed deltas | Measure both where the runtime is present and where the complete prerequisite set must be installed. Agree a threshold after the baseline. |

## Shared control boundary

Use a single optional window client of the existing authenticated engine. Read `status --json` for confirmed engine and pack state and `audio status` / `audio outputs` for output policy, availability and capabilities. Keep requested and confirmed values distinct. For the spike, invoke existing supported CLI commands directly with argument arrays and bounded deadlines. Avoid shell expansion and path or device-ID interpolation. Keep the existing tray, menu, bar and CLI in control of the same engine. Serialize writes in the client and refresh after acknowledgements and ambiguous timeouts. Sample on window focus and use bounded polling while visible until a subscription contract is justified.

Agree these missing contracts before adding implementation children:

- **Preview:** Play a bounded local clip without the global input hook. Consider reuse of the pack decoder behind an explicit preview request or a short-lived local preview service. Define volume and output policy, preemption and the failure response. Keep decoding off input/audio callbacks.
- **Import:** Reuse the current pack validator and directory layout. The concept's structural check is only a preview. The native import must validate decoded slice bounds, names and provenance, confirm conflicts, preserve recordings and apply changes atomically. Expose a safe open-folder action and link the format guide.
- **Readiness:** Define how the window can query each platform’s actual permission state without silently requesting broader rights.
- **Diagnostics:** Default to status categories and relevant error codes. Exclude keystrokes, recordings, credentials and unnecessary file or device paths.

[Klicky architecture](https://github.com/Muneer320/klicky/blob/master/docs/ARCHITECTURE.md) · [CLI contracts](https://github.com/Muneer320/klicky/blob/master/docs/CLI.md) · [Sound pack format](https://github.com/Muneer320/klicky/blob/master/docs/SOUND_PACKS.md)

## Bounded implementation stack

| Child proposal | Dependency | Reviewable deliverable |
| --- | --- | --- |
| A. Native framework spike | Experience and platform priorities agreed | Tauri and Qt Quick comparison, measured budgets, packaging notes and keyboard/screen-reader evidence. Toolkit owner to be assigned. |
| B. Window shell and confirmed Home | A approved | Optional window, engine lifecycle and playback state, one authenticated command path and identical behavior when existing controls are used at the same time. |
| C. Library and local previews | B and preview contract | Search, select and preview packs without enabling global input. Verify Pause and current policy after commands. |
| D. Validated import | C and import contract | Review local folder validity, preserve an existing pack on conflict and rollback failures. Link folder and format guidance. |
| E. Setup and settings | B and readiness contract | Platform setup, startup, read-only update checks and safe diagnostics. |
| F. Qualification and docs | B–E | Windows Narrator, macOS VoiceOver, Linux Orca where supported, keyboard navigation, scaled layouts, light/dark and reduced motion. Exercise output loss, timeout, external changes, closing the window and headless install. |

Ownership should be agreed per child. Keep the parent and any unstarted children in Todo until the scope is approved.
