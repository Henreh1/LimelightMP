# Evidence-led networking foundation

## Decision

LimelightMP will move toward Unreal's native authority, ownership, possession,
replication, RPC and travel lifecycles wherever *Dead as Disco* exposes usable
surfaces. This is a staged replacement programme, not a speculative rewrite.

The current relay, reflected scans, camera following, teleport/rescue logic, UI
recovery and lifecycle workarounds remain the known compatibility path while the
replacement is measured. They are useful diagnostics and a safe rollback route,
but they are not the desired permanent architecture.

No engine-native path is considered proven merely because a matching cooked
function exists. Archive can identify the candidate; Probe must observe it in a
real host/client session.

## Evidence roles

| System | Responsibility | Proof boundary |
| --- | --- | --- |
| **Limelight Archive** | Offline/static compatibility authority. Decodes the installed build, maps cooked networking surfaces and compares future game builds. | Establishes that a class, function, property or bytecode path exists. Evidence remains labelled **Exact**, **Reconstructed** or **Inferred**; it does not prove runtime order or ownership. |
| **Limelight Probe** | Focused runtime verifier. Records the actual controller, pawn, camera, authority, local-player index, RPC, replication, travel and performance behaviour in a bounded live capture. | A behaviour becomes runtime evidence only after it is observed in the required host/client role and a control run. |
| **Current LimelightMP path** | Compatibility bridge, diagnostic baseline and instant rollback path while native slices are introduced. | Known behaviour, including its current limitations; not the final networking design. |
| **Limelight Handshake** | Later pre-join compatibility layer for versions, required content, hashes and settings. | Prevents known setup mismatches; it does not establish gameplay correctness. |

## Verified Archive baseline

The retained-mapping scan for the installed UE5.7 *Dead as Disco* build is the
static baseline for this milestone.

| Field | Verified value |
| --- | ---: |
| Decoded packages | 18,451 / 18,451 |
| Decode failures | 0 |
| Reflected classes | 2,358 |
| Reflected functions | 9,248 |
| Kismet instructions | 118,367 |
| Mesh records | 2,077 |
| Multiplayer/network signals | 16,246 |
| Camera/reset trace entries | 458 |
| Build fingerprint | `e195a589d0a8fd125eb3cae99b96e6eeca9d55c7c3dc54cf9785b2a0c3ebefa7` |
| Retained-mapping hash | `f32dd7940d05b5386120973d766d94c08bead1ccc2b6d64376830ca77700711e` |
| Full index | `unreal-bf1762ca7bdb089d779d` |
| Network report | `network-d0bd1da1eac119ea03d8` |

The report separates 11,472 replication signals, 3,795 client-presentation
signals, 954 ownership signals, 22 travel/respawn signals and three direct
server-authority signals. Those counts are search evidence, not 16,246 promised
integration points.

Archive surfaces the cooked Pagoda GameMode and GameState, PlayerController
variants, PlayerState, Pawn and PlayerCameraManager paths alongside possession,
`ClientRestart`, view-target, respawn and travel evidence. Exact examples include
the reliable server RPC `Server_Evaluate Walking`, the reliable client RPC
`Client_ShowCombatSummary`, and the GameMode functions `DoPlayerRespawn`,
`ResetPlayerAttributesForRespawn` and `RespawnAllPlayers`. Availability at
runtime, call order and suitability for LimelightMP still require Probe.

## Milestone A: build the static networking map

Produce one reviewable, Archive-derived inventory rather than searching the
whole object system during gameplay. Every entry records:

- gameplay lane: authority, ownership, replication/RPC, presentation, respawn or
  travel;
- package, class, function/property, net flags and relevant dependencies;
- Archive evidence grade: Exact, Reconstructed or Inferred;
- the LimelightMP behaviour it might replace;
- the runtime question Probe must answer; and
- its state: **Candidate**, **Probe observed**, **Accepted** or **Rejected**.

The first map must cover:

| Surface | Static questions to answer |
| --- | --- |
| GameMode / GameState | Which class owns player admission, spawn, respawn, level state and listen-server authority? |
| PlayerController variants | Which controller is selected in Dive Bar, story, arena, menu, replay and intro-flow worlds? Which survive travel? |
| PlayerState | Which identity and gameplay values replicate independently of a pawn? |
| Pawn / character | Which objects are possessed, replicated and restarted for Charlie and Chuckles? |
| PlayerCameraManager / HUD | Which local controller selects each view target and presentation layer? |
| Possession / `ClientRestart` | Which server and client functions bind controller, pawn, input and camera after spawn or travel? |
| View target | Where are `SetViewTarget`, `OnSetViewTarget` or equivalent camera resets issued? |
| Respawn / travel | Which calls destroy, preserve or recreate controllers, pawns, local players, HUD and cameras? |
| Replication / RPC | Which existing functions carry authoritative state or client presentation without LimelightMP polling? |

The static map narrows Probe allowlists and implementation choices. It does not
authorise a hook solely because a familiar Unreal name appears in cooked data.

The first inventory is now recorded in
[Archive-derived networking surface map](ArchiveNetworkingSurfaceMap.md). It
also records negative findings so an attractive but unsupported RPC or
replication assumption cannot quietly become design truth.

## Milestone B: prove the camera reset and disconnect sequence

The first focused Probe campaign targets the current client camera-reset and
disconnect failure. Each run follows Probe's bounded workflow: establish a
baseline, mark the intended action, perform one action, then stop and save the
capture. Because map travel ends a capture, pre-travel and post-travel evidence
are separate, linked generations.

### Roles and identity

Every event and snapshot must distinguish:

- listen-server controller 0, Charlie, its PlayerState and camera manager;
- listen-server controller 1, Chuckles, its PlayerState and camera manager;
- the remote client's local controller, possessed pawn, PlayerState and camera
  manager; and
- world/map identity, net mode, authority/ownership and local-player index.

Object addresses alone are insufficient across travel. The capture report must
also retain stable role labels, class paths and generation IDs.

### Capture set

1. Stable Dive Bar baseline with both players connected and no corrective logic
   firing.
2. Initial client connection from admission through possession, input readiness
   and first valid camera target.
3. Normal movement and camera control, with one host input and one client input
   as separate control captures.
4. The final seconds before the host initiates the known failing level change.
5. Client post-travel entry from the new world becoming available through pawn
   possession, `ClientRestart`/acknowledgement and camera assignment.
6. One sublevel transition that currently produces a black screen or misplaced
   Chuckles.
7. A controlled client disconnect followed by reconnect.
8. A respawn/restart path that does not include a map change.

Run each failing case with the compatibility corrections enabled, then repeat
with only the specific candidate native slice enabled. Do not disable the whole
fallback stack at once.

### Candidate events and state

Archive candidates for the allowlist include possession/unpossession,
`ClientRestart`, possession acknowledgement, PlayerController view-target
changes, PlayerCameraManager `OnSetViewTarget`, GameMode respawn functions and
travel callbacks. Probe must first confirm their callable runtime identities for
this build.

At each relevant event, record readable state for:

- PlayerController: pawn, acknowledged pawn, PlayerState, PlayerCameraManager,
  control rotation, auto-manage-camera state and local-player index;
- pawn: controller, owner, PlayerState, local/remote role and movement replication
  state;
- PlayerCameraManager: current and pending view target plus camera-cache identity
  where safely readable;
- world/network: map, net mode, server connection and travel generation; and
- performance: frame time and the rate/cost of LimelightMP corrective scans.

The capture must reveal the real ordering rather than assume Unreal's textbook
sequence. The working hypothesis to test is:

```text
travel or respawn begins
  -> old pawn/controller relationship changes
  -> authoritative pawn becomes available
  -> client restart/possession acknowledgement completes
  -> local camera manager receives the correct view target
  -> input and presentation become ready
```

The milestone is complete when the captures identify the first event or state
that diverges on the affected client, and the same instrumentation does not
report that divergence in the control run. A plausible trace is not enough.

## Milestone C: introduce native slices behind rollback flags

Implementation begins only after Milestones A and B make the first replacement
slice specific. Work proceeds in this order unless evidence changes it:

1. **Baseline and observability.** Preserve the known-good payload, name each
   workaround, measure its frequency and cost, and add no-op feature flags.
2. **Ownership and possession.** Adopt the verified controller/pawn lifecycle for
   the remote player. Stop the matching ownership scan or correction only after
   the native path owns every tested spawn and restart.
3. **Camera lifecycle.** Let the verified local PlayerController and
   PlayerCameraManager path establish the client view target. Retire camera
   mirroring/reset loops one at a time.
4. **Authority and gameplay messages.** Move suitable state and actions onto
   verified server-authoritative replication/RPC surfaces, retaining the relay
   where the game has no safe native equivalent.
5. **Travel, respawn and reconnect.** Use the verified GameMode,
   PlayerController, PlayerState and travel lifecycle instead of teleport,
   rescue or UI-recovery guesses.
6. **Local presentation.** Bind HUD, dialogue, audio, rhythm and gameplay cues to
   the correct local controller and replicated state.
7. **Retirement.** Remove a fallback only after its replacement passes the gates
   below and at least one release remains able to re-enable it.

Suggested flags are deliberately independent: native ownership, native camera,
native gameplay messages, native travel and native presentation. The default
stays on the compatibility path until a slice is accepted. A failure switches
only that slice back; it must not force a different build or invalidate a test
session.

## Regression gates

Every candidate slice is compared with the preserved baseline on the same game
build and test route.

| Gate | Acceptance evidence |
| --- | --- |
| Ownership and input | No cross-control; Charlie and Chuckles retain the intended controller, pawn and local-player identity through connect, respawn and travel. |
| Camera | Correct view target after every tested lifecycle event, no sustained camera correction loop, no uncommanded drift and no floor/black-screen camera. |
| Travel | Ten Dive Bar-to-level entries and ten representative sublevel transitions without disconnect, lost pawn, black screen or manual rescue. |
| Reconnect | Five disconnect/reconnect cycles restore possession, camera, HUD and input without restarting the host. |
| Dialogue and HUD | Exactly one intended dialogue/presentation instance per player; both roles can dismiss their local UI and retain complete HUD state. |
| Gameplay presentation | Required replicated warnings, effects, enemy reactions, damage, finishers, hearts, audio and rhythm cues remain visible and correctly timed. |
| Performance | Median and 99th-percentile frame time do not regress by more than 5% from the preserved baseline, and the removed workaround's scan/correction rate reaches zero. |
| Rollback | Disabling the candidate flag restores the previous behaviour without reinstalling or rebuilding the payload. |

Ten successful transitions do not prove every level forever; they are the
minimum admission gate for the next test ring. Crashes, disconnects or ownership
ambiguity fail the gate even if the visible result looked correct once.

## Evidence language

Use these terms consistently in issues, reports and release notes:

- **Archive candidate** — a relevant static surface exists.
- **Probe observed** — the surface and event were recorded in the named role and
  build.
- **Accepted slice** — repeated host/client tests passed every applicable gate
  with rollback available.
- **Proven foundation** — reserved for the integrated engine-native path after
  the complete regression route passes. LimelightMP has not reached this state.

Each decision record names the Archive report/index, Probe session IDs, game and
payload versions, enabled flags, observed call order, performance comparison,
known counterexamples and rollback result. This keeps the architecture tied to
evidence rather than accumulating another layer of hopeful fixes.

## Roadmap boundary

Archive remains the offline compatibility and build-diff authority. Probe
remains the live verifier. Limelight Handshake follows as the pre-join
compatibility layer once the ordinary host/join lifecycle is reliable enough
that a content mismatch can be separated from a networking failure.

Until then, the existing LimelightMP path is preserved and distributable. This
document deliberately changes the next engineering milestone, not today's live
test build.
