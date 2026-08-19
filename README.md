# LimelightMP

LimelightMP is the experimental online co-op runtime bundled with Limelight for
*Dead as Disco*. Both players run and render the game locally. The host owns the
authoritative vanilla couch-co-op world, while the authenticated relay forwards
the friend's input to Chuckles.

This repository owns the multiplayer runtime. Limelight owns its WPF page,
models, and services separately, then bundles only a verified multiplayer
payload produced here.

## Layout

- `Runtime` contains the current host and client UE4SS Lua scripts.
- `Relay` contains the authenticated UDP input relay and shared protocol.
- `Native` contains the UE4SS native controller bridge.
- `artifacts/payload` is the ignored, generated package ready for Limelight.
- The sibling Limelight repository stores its verified copy in
  `Payloads/Multiplayer`.

## Build

The native bridge is pinned to UE4SS commit
`c2ac246447a8bcd92541070cb474044e7a2bbbe6`.

```powershell
.\Bootstrap-Dependencies.ps1
.\Build-Payload.ps1 -SyncToLimelight
```

The first command downloads the pinned UE4SS source into an ignored `vendor`
directory. The second builds the relay and native bridge, packages both Lua
scripts, writes a hash manifest, and updates the sibling Limelight repository's
bundled payload. Pass `-LimelightRoot` when the repositories are not siblings.

`Build-Payload.ps1 -SkipBuild` can repackage existing relay/native outputs. For
verification or migration, explicit `-RelayBinary` and `-NativeBinary` paths can
be supplied instead.

## Visual Studio

Open `LimelightMP.sln` for multiplayer runtime work. Limelight's own solution
contains only the application-side integration and bundled release payload.

## Security and compatibility

The friend code contains a private address and a random relay secret. Codes,
session logs, Tailscale addresses, crash dumps, and generated role files must
never be committed. Runtime and network protocol versions are recorded
separately so incompatible builds can fail clearly.

## A real talk

This is jank personified, the devs can and will do better but it was fun toying with this and maybe Ill continue I am not so sure :D
