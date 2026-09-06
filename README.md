<h1 align="center">LIMELIGHTMP</h1>

<p align="center">
  <strong>Two PCs. One very experimental dance floor.</strong><br>
  An online co-op prototype for <em>Dead as Disco</em>, built into Limelight.
</p>

<p align="center">
  <a href="https://github.com/Henreh1/Limelight">Limelight</a> &bull;
  <a href="https://henreh1.github.io/LimelightWiki/">Documentation</a> &bull;
  <a href="https://github.com/Henreh1/LimelightMP/issues">Report an issue</a>
</p>

> [!WARNING]
> LimelightMP is an experimental prototype, not a finished multiplayer release.
> Expect rough edges, desyncs and game updates to break things while it is being
> developed.

## About LimelightMP

LimelightMP turns *Dead as Disco's* local couch co-op into an experimental
online session. Both players run and render their own copy of the game. The host
owns the real couch co-op world, while the friend's controller input is sent to
the host and applied to Chuckles.

There is no video stream. The client receives the host game's replicated world
and renders it locally, including a client-local camera. Tailscale provides the
private route between the two PCs, and Limelight handles installing, starting
and cleaning up the correct multiplayer role.

## How it works

<p align="center">
  <img src="Assets/README/LimelightMPSimple.png" alt="Hand-drawn LimelightMP host and client architecture diagram" width="100%">
  <br>
  <em>The original highly scientific LimelightMP networking diagram.</em>
</p>

1. The host starts the session and owns the authoritative vanilla couch co-op
   world.
2. LimelightMP gives the host game a virtual second controller slot for
   Chuckles.
3. The client sends authenticated controller input to the host relay over the
   private Tailscale connection.
4. The host applies that input to Chuckles inside its local game.
5. Unreal's listen-server replication sends the host-owned world to the client,
   which renders the action locally. No gameplay video is streamed.

In plain English: the host runs the real co-op game, the friend remotely
controls player two, and both PCs draw their own view of the same session.

## What each part does

| Component      | Role                                                                                       |
| -------------- | ------------------------------------------------------------------------------------------ |
| Host runtime   | Owns the couch co-op session and host-authoritative world                                  |
| Client runtime | Sends the friend's input and follows the replicated Chuckles player                        |
| Input relay    | Authenticates and transports controller input over UDP                                     |
| Native bridge  | Exposes the virtual player-two controller to the host game                                 |
| Limelight      | Installs the right role, starts the relay, launches through Steam and shows session events |
| Tailscale      | Provides the private network route between both players                                    |

## Requirements

- Windows 10 or Windows 11, 64-bit.
- A Steam copy of *Dead as Disco* on both PCs.
- The same supported game build on both PCs.
- The same Limelight and LimelightMP payload version on both PCs.
- Tailscale installed, signed in and connected on both PCs.
- An Xbox-compatible controller is recommended for the client.

## Getting started

1. Install the same Limelight test build on both PCs.
2. Connect both PCs through Tailscale and confirm that they can see each other.
3. Open Limelight's Multiplayer page and choose the host role on the host PC.
4. Share the generated friend code privately with the second player.
5. Enter the code on the client PC and choose the client role.
6. Launch the game from Limelight on both PCs.
7. The host controls Charlie and owns the session. The client controls Chuckles.

> [!CAUTION]
> A friend code contains a private network address and a random relay secret.
> Only share it with the person joining your session, and never post it publicly.

## Current state

The core host, client, relay and controller-bridge path is working, but this is
still a prototype. The current focus is making full play sessions reliable
rather than presenting LimelightMP as finished netcode.

| Area               | Current state                                                                                       |
| ------------------ | --------------------------------------------------------------------------------------------------- |
| Host simulation    | Uses the game's real local couch co-op session                                                      |
| Friend input       | Authenticated and forwarded to the host's virtual player-two slot                                   |
| Client rendering   | Runs locally from the replicated host world; no video streaming                                     |
| Travel presentation| Holds the game's local fade through Startup/reconnect until recovery and Chuckles' camera are stable |
| Compatibility      | Requires matching supported game and LimelightMP versions                                           |
| Still experimental | Level transitions, cameras, dialogue, rhythm sync, player-local menus, audio and replicated effects |

If a session fails, please include a Limelight test report when opening an issue.
Do not upload friend codes, Tailscale addresses or anything else private.

## Roadmap

The immediate priority remains the multiplayer foundation: reliable level and
sublevel travel, stable client presentation and controls, predictable rhythm and
audio, complete replicated gameplay cues, and sensible frame times across a full
session.

The next architecture milestone is an evidence-led move toward Unreal's native
authority, ownership, possession, replication/RPC and travel lifecycles. The
verified offline **Limelight Archive** report will first narrow the exact cooked
GameMode, GameState, controller, pawn, camera, respawn and travel surfaces. A
focused **Limelight Probe** campaign will then establish their real host/client
ownership and event order, beginning with the current camera-reset and disconnect
case.

This is not a big-bang rewrite. The current workaround-heavy path remains the
compatibility baseline and rollback route while native slices are introduced
behind independent feature flags and measured against camera, travel, reconnect,
dialogue, ownership and frame-time gates. Static evidence is not runtime proof;
no replacement is called proven until Probe observes it in repeatable host/client
sessions. See [Evidence-led networking foundation](Docs/NetworkingFoundation.md)
for the milestone and test design.

Once that foundation is dependable, **Limelight Handshake** will become the
pre-join compatibility assistant inside Limelight's existing Host and Join flow.
Its first version will compare protocol and payload versions, host-required mods
and hashes, then present a plain-language **Ready**, **Warnings**, or **Blocked**
result before the game connection is attempted. It will also provide a redacted,
copyable report and a re-check action.

The fuller design covers Stagehand content, character replacements, songs,
arenas, dependencies and gameplay-affecting settings while keeping shared data
privacy-safe. Handshake will not silently redistribute mod archives or copyrighted
game content. See [Limelight Handshake](Docs/LimelightHandshake.md) for the staged
design and boundaries.

## Repository layout

- `Runtime` contains the host and client UE4SS Lua scripts.
- `Relay` contains the authenticated UDP input relay and shared protocol.
- `Native` contains the UE4SS native controller bridge.
- `Docs` contains the evidence-led networking roadmap, multiplayer protocol and
  feature designs.
- `artifacts/payload` is the ignored generated package ready for Limelight.
- The sibling Limelight repository stores its verified release copy in
  `Payloads/Multiplayer`.

## Building from source

The native bridge is pinned to UE4SS commit
`c2ac246447a8bcd92541070cb474044e7a2bbbe6`.

```powershell
.\Bootstrap-Dependencies.ps1
.\Build-Payload.ps1 -SyncToLimelight
```

The bootstrap script downloads the pinned UE4SS source into an ignored `vendor`
directory. The payload script builds the relay and native bridge, packages both
Lua roles, writes the hash manifest and updates the sibling Limelight
repository's bundled payload.

Use `-LimelightRoot` when the repositories are not siblings.
`Build-Payload.ps1 -SkipBuild` can repackage existing relay and native outputs.
Explicit `-RelayBinary` and `-NativeBinary` paths are also available for
verification or migration.

## Security and compatibility

Friend codes, session logs, Tailscale addresses, crash dumps and generated role
files must never be committed. Runtime and network protocol versions are tracked
separately so incompatible builds can stop with a clear error instead of trying
to communicate incorrectly.

## Real talk

This is jank personified. The devs can and will do better, but it was fun toying
with this and maybe I'll continue. I'm not so sure :D

Built by Henreh as an experimental companion to Limelight.

<p align="center"><strong>Henreh &lt;3</strong></p>
