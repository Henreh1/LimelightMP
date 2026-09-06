# Archive-derived networking surface map

## Scope and source

This is the first static map for LimelightMP's engine-native networking
milestone. It is deliberately narrower than Archive's full 16,246-signal report:
only surfaces relevant to player ownership, camera lifecycle, respawn, travel,
HUD and the first authority/RPC experiment are retained here.

| Source | Identity |
| --- | --- |
| Installed game build | UE5.7 *Dead as Disco* |
| Archive index | `unreal-bf1762ca7bdb089d779d` |
| Archive network report | `network-d0bd1da1eac119ea03d8` |
| Build fingerprint | `e195a589d0a8fd125eb3cae99b96e6eeca9d55c7c3dc54cf9785b2a0c3ebefa7` |
| Retained-mapping hash | `f32dd7940d05b5386120973d766d94c08bead1ccc2b6d64376830ca77700711e` |

Archive evidence is static. **Exact** means the cooked record or reflected flags
were decoded exactly; it does not mean the game calls that surface in our
session. **Inferred** means Archive found a named relationship or reference that
still needs semantic and runtime confirmation. **Verification target** is an
explicit Archive recommendation for Probe, not a decoded game function.

The report's `Replicated` lane is also a search lane, not proof that every listed
Blueprint-visible property crosses the network. Entries whose decoded metadata
says `notify=None` remain candidates until Probe observes a remote change or an
RPC/replication trace establishes the route.

## Static surface inventory

| ID | Area | Cooked package or engine surface | Static finding | Evidence | Probe question | Candidate replacement |
| --- | --- | --- | --- | --- | --- | --- |
| `GM-01` | GameMode | `Pagoda/Content/Pagoda/Core/GameModes/BP_PagodaGameMode.uasset` | `DoPlayerRespawn`, `ResetPlayerAttributesForRespawn` and `RespawnAllPlayers` are reflected Blueprint functions. | Exact | Which role calls each function, which controller/pawn is supplied, and does it lead to `ClientRestart`? | Manual pawn rescue after respawn. |
| `GM-02` | GameMode variants | Story, Infinite Disco, Dive Bar and Startup `BP_PagodaGameMode*` packages | Mode-specific GameModes are present in the ownership lane. | Inferred | Which class is authoritative in each test map, and is the controller preserved or replaced? | Broad per-map lifecycle guessing. |
| `GS-01` | GameState | `Pagoda/Content/Pagoda/Core/GameModes/BP_PagodaGameState.uasset` | Level-end, song and transition-related state is retained, including `bHasStartedLevelEndFlow`, `LastPlayedSong` and `OnCleanupAttackObjectsForTransition`. | Exact static entries | Which values actually replicate to the remote client, and in what order around transition? | Client music and transition polling where native state is sufficient. |
| `GS-02` | Infinite Disco GameState | `Pagoda/Content/Pagoda/Core/GameModes/InfiniteDisco/BP_PagodaGameState_InfiniteDisco.uasset` | Reliable multicast RPCs exist for `Multicast_AddRoundScore`, `Multicast_PlayInfiniteDiscoIntro`, `Multicast_PlayIntroAnimation` and `Multicast_ShowRoundUI`. | Exact | Are these invoked on the remote client in a normal host session, and do missing calls explain HUD/intro divergence? | Duplicate LimelightMP UI/intro recovery for events the game already multicasts. |
| `PC-01` | PlayerController | `Pagoda/Content/Pagoda/Characters/Player/BP_PagodaPlayerController.uasset` | The default controller references `BP_PlayerCameraManager_C` and a Pagoda multiplayer session component. `Client_ShowCombatSummary` is a reliable client RPC. | Exact RPC; inferred references | Which instance belongs to Charlie, Chuckles and the remote local player? Which one receives the client RPC? | Full-controller scans and ambiguous first-controller selection. |
| `PC-02` | Dive Bar controller | `Pagoda/Content/Pagoda/Characters/Player/BP_PagodaDiveBarPlayerController.uasset` | `ReceivePossess` is an exact Blueprint event. | Exact | Does it fire for both couch players, the remote render pawn, or only server-owned controllers? | Post-load possession polling in the Dive Bar. |
| `PC-03` | Main-menu controller | `Pagoda/Content/Pagoda/Characters/Player/BP_PagodaMainMenuPlayerController.uasset` | `SetInitialCameraViewTarget` is a Blueprint-callable function; the default object records `bAutoManageActiveCameraTarget=False`. | Exact function; inferred default reference | Is this controller ever retained into level selection/travel, and can its camera policy leak into the client world? | Camera resets based only on visible map state. |
| `PC-04` | Other controller variants | Replay and Startup Intro Flow `BP_Pagoda*PlayerController.uasset` packages | Separate controller variants and Pagoda session components exist. Replay references `BP_PlayerCameraManager_C`. | Inferred | Which variant exists before and after intro, story and replay transitions? | Treating every map as the same controller lifecycle. |
| `PS-01` | PlayerState | `Pagoda/Content/Pagoda/Characters/Player/BP_PagodaPlayerState.uasset` | A Pagoda PlayerState, ability-system component and multiplayer session component are retained. | Inferred relationships | Is one PlayerState stable across pawn replacement and travel, and which controller/pawn owns it on each machine? | Using pawn identity as the only persistent player identity. |
| `PAWN-01` | Base player pawn | `Pagoda/Content/Pagoda/Characters/Player/BP_PagodaPlayerCharacter.uasset` | Player camera pitch, focus target, interaction, danger indicators and local presentation components are retained. | Exact static entries; inferred roles | Which fields differ between authoritative couch pawn, replicated Chuckles and the client-local render pawn? | Proxy assumptions based only on class/name matching. |
| `PAWN-02` | Charlie | `Pagoda/Content/Pagoda/Characters/Player/BP_PagodaPlayerCharacter_Charlie.uasset` | `Server_Evaluate Walking` is a reliable server RPC and `Multicast_Evaluate Walking` is a multicast RPC. | Exact | Do these calls establish a reusable authority pattern, or are they Charlie-specific animation plumbing? | Treating any named server RPC as general player movement networking. |
| `PAWN-03` | Chuckles | `Pagoda/Content/Pagoda/Characters/Player/BP_PagodaPlayerCharacter_Chuckles.uasset` | Chuckles-specific presentation properties are present, but the report exposes no equivalent gameplay server RPC. | Exact static entries; negative finding | Is Chuckles driven entirely by the host's local controller path, and which pawn is replicated to the remote client? | Inventing an unproven Chuckles RPC path. |
| `PAWN-04` | Spectator | `Pagoda/Content/Pagoda/Characters/Player/BP_PagodaSpectatorPawn.uasset` | `ReceivePossessed` is marked Blueprint-authority-only. | Exact | Does the client temporarily enter a spectator pawn during connection or travel? | Mistaking a spectator/intermediate pawn for the final render pawn. |
| `CAM-01` | Camera manager | `Pagoda/Content/Pagoda/Camera/BP_PlayerCameraManager.uasset` | `PagodaCameraViewSourceModifier` is retained in the static replication lane. Camera-stack and camera-settings functions are exact. | Exact static entries; inferred role | Which local controller owns each manager, and when does its current/pending view target change? | `ensureCamera`, `bindCamera`, `refreshCameraReferences` and continuous proxy following. |
| `CAM-02` | View-target modifier | `Pagoda/Content/Pagoda/Camera/Modifiers/BP_PagodaCameraDitherModifier.uasset` | `OnSetViewTarget` is an exact Blueprint event. Equivalent UGC camera modifiers expose the same event. | Exact | What calls this event on host and client, with which old/new target and local-player identity? | Blind `SetViewTargetWithBlend` correction after a bad camera is already visible. |
| `CAM-03` | Engine restart | `/Script/Engine.PlayerController:ClientRestart` | Archive explicitly requests controller-to-pawn ownership before and after this call. | Verification target | Does it fire for the remote controller after connection, respawn and map travel? What is the pawn at entry and exit? | Repeated local-controller/pawn rebinding. |
| `CAM-04` | Engine view target | PlayerController `SetViewTarget`/`SetViewTargetWithBlend` and PlayerCameraManager changes | Archive explicitly requests per-local-player view-target tracing. | Verification target | Which controller changes the camera, does it target Chuckles or the render proxy, and which call first diverges? | Camera mirroring and reset loops. |
| `HUD-01` | HUD owner | `Pagoda/Content/Pagoda/Core/GameModes/BP_PagodaHUD_Base.uasset` | `HudWidget` is retained as the configured HUD class relationship. | Exact property; inferred relationship | Which PlayerController owns each HUD instance after join and travel? | Global HUD show/hide correction without player ownership. |
| `HUD-02` | HUD canvas | `Pagoda/Content/Pagoda/UI/Game/WBP_HUDCanvas.uasset` and `WBP_GameHUD.uasset` | `UpdateMainHUDVisbility` and `UpdateWholeHUDVisibility` are exact functions. Health, fever and ability widgets are `RepSkip` local widget references. | Exact | Are both players creating their own local canvas, and is the client missing data or the whole owner-bound widget? | Reconstructing client HUD state before checking local widget ownership. |
| `TRAVEL-01` | Map travel | Engine travel lifecycle plus Pagoda GameMode/GameState transition state | The focused Archive travel lane contains exact Pagoda respawn functions but no equally strong game-specific server-travel function; name-only projectile/FX matches are false leads. | Exact gap | Record the pre-map boundary and the earliest new-world possession/restart/camera events. | `recoverClientTransitionPresentation`, transition fade hiding and delayed map-state scans. |
| `RESCUE-01` | Pawn recovery | Current LimelightMP host runtime | `teleportChucklesBesideCharlie`, `rescueChucklesAfterCharlieTransition` and `rescueChucklesIfFalling` repair visible fallout after ownership/travel diverges. | Current implementation | Which missing native lifecycle event would have placed or restarted Chuckles correctly? | Automatic and manual pawn teleport/rescue. |

## Controller and presentation chain to verify

The most promising static chain is:

```text
authoritative GameMode
  -> mode-specific GameState
  -> Pagoda PlayerController + PlayerState
  -> possessed Charlie/Chuckles pawn
  -> local PlayerCameraManager view target
  -> controller-owned HUD and local audio/presentation
```

Probe must identify three separate instances in that chain: host Charlie, host
Chuckles and remote-client Chuckles presentation. A class path alone cannot
distinguish them.

## First accepted and rejected hypotheses

These are starting hypotheses, not implementation decisions.

| Hypothesis | Static disposition | Runtime proof required |
| --- | --- | --- |
| The client camera fails because `ClientRestart` binds a different pawn than the later view target. | Plausible; Archive explicitly targets both events. | Paired ownership and camera snapshots around both calls. |
| The main-menu controller's disabled auto-camera policy survives the level-select transition. | Possible but weak. | Controller class/object identity before and after travel. |
| Chuckles can reuse Charlie's `Server_Evaluate Walking` RPC as general movement networking. | Rejected as a design assumption. | The RPC is exact but Charlie-specific; no Chuckles equivalent is present. |
| Every `REP_NOTIFY` lane entry is replicated gameplay state. | Rejected. | The decoded metadata frequently says `notify=None`; only remote observation or a verified replication route can promote it. |
| The current black screen is only a fade widget problem. | Rejected as a complete explanation. | The same transition must correlate HUD visibility with pawn, controller and camera ownership. |
| Teleporting Chuckles proves travel recovery. | Rejected. | A teleport repairs location but cannot prove possession, view target, HUD, audio or input readiness. |

## Promotion rules

An entry moves from **Archive candidate** to **Probe observed** only when a named
capture records the relevant role, object identity, event and state change. It
moves to **Accepted slice** only after the replacement passes the regression
gates in [NetworkingFoundation.md](NetworkingFoundation.md) with its individual
rollback flag tested.

The map is intentionally allowed to record negative findings. Discovering that
a tempting function is absent, local-only or called in the wrong role is useful
evidence and prevents another workaround from hardening into architecture.
