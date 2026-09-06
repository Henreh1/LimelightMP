# Limelight Handshake

## Purpose

Limelight Handshake is the planned pre-join compatibility assistant for
LimelightMP. Before Unreal connects the two game instances, the host and client
exchange a small, privacy-safe description of the content and settings relevant
to that session. Limelight compares the two sides and explains whether the
session is ready, may have harmless differences, or must be corrected first.

Handshake belongs inside Limelight's existing **Host and Launch** and **Join and
Launch** flow. It is not a separate application and does not replace LimelightMP's
authenticated input relay or Unreal networking.

## Roadmap position

Handshake is important, but it must not interrupt the current foundation work.
The [evidence-led networking foundation](NetworkingFoundation.md) comes first:
Archive narrows the cooked engine surfaces, Probe verifies their live ownership
and event order, and LimelightMP replaces compatibility workarounds only behind
measured rollback flags. Reliable travel, client controls and cameras, gameplay
replication, audio and rhythm behaviour, crash resistance, and frame-time
stability remain the first priority. Handshake implementation begins once the
normal host/join path is stable enough that compatibility failures can be
distinguished from networking failures.

## Player experience

1. The host prepares a session in Limelight and chooses how relevant content is
   treated: **required**, **optional**, **cosmetic**, or **forbidden**.
2. Limelight creates a session manifest from the host's active multiplayer
   environment.
3. The client enters the normal friend code. Before the game connection is
   attempted, both Limelight instances exchange authenticated handshake data.
4. Each side validates the remote manifest and Limelight presents one result:
   - **Ready** — no blocking differences were found.
   - **Warnings** — the session may continue, but optional or cosmetic content
     differs.
   - **Blocked** — a protocol, required-content, forbidden-content, dependency,
     or gameplay-setting mismatch must be resolved.
5. Every difference is written in human language, showing what the host expects,
   what the client has, why it matters, and the suggested action.
6. The player can copy a redacted diagnostic report or choose **Re-check** after
   correcting their setup.

The final confirmation remains a player decision whenever only warnings remain.
Limelight must never disguise a mismatch as a successful check.

## Host policy

The host is authoritative for session compatibility policy, not for installing
files on another person's PC.

| Policy | Meaning | Default result when different |
| --- | --- | --- |
| Required | Both players need the declared item and compatible identity | Blocked |
| Optional | The session supports the item but does not depend on it | Warning |
| Cosmetic | A visual-only difference is allowed unless that asset must replicate | Ready or Warning |
| Forbidden | The item or setting is not allowed for this session | Blocked |

Limelight should suggest classifications from known metadata, but the host sees
and confirms the resulting policy. An item must not be assumed cosmetic merely
because its archive name sounds cosmetic.

## Privacy-safe manifest

Handshake exchanges only information needed to make the compatibility decision.
A manifest may include:

- LimelightMP version and network protocol version.
- Supported Dead as Disco build identity.
- Stagehand runtime version and relevant active Stagehand mods.
- Required character slots, model replacements, songs or playlists, arenas, and
  their declared dependencies.
- Stable mod identifiers, declared versions, compatibility hashes, category and
  host policy.
- Gameplay-affecting LimelightMP or mod settings using canonical setting names
  and values.
- Optional source metadata such as a Nexus page or project URL when the mod
  author or local metadata provides it.

The manifest must not include:

- Local absolute paths, Windows account names, machine names, or unrelated file
  listings.
- Tailscale addresses, friend-code secrets, relay authentication material, or
  other connection credentials in reports.
- Save data, Steam account identifiers, crash dumps, or general Limelight logs.
- Mod archives, extracted assets, copyrighted game files, or enough file content
  to reconstruct them.

Identifiers and setting names should be canonicalised before comparison. Hashes
identify the declared required content; they are not permission to distribute
that content.

## Comparison rules

Handshake evaluates structure before content:

1. Reject malformed, oversized, unauthenticated, replayed, or unsupported
   manifests.
2. Compare handshake schema, LimelightMP version, protocol version and supported
   game build.
3. Resolve each host policy item against the client's canonical inventory.
4. Compare dependency presence and compatible versions before comparing leaf
   content.
5. Compare hashes where exact content is required. A matching display name is
   not sufficient.
6. Compare only gameplay-affecting settings declared by the host policy or the
   relevant mod metadata.
7. Produce deterministic differences so both PCs show the same outcome and
   diagnostic identifiers.

A useful difference contains a stable code plus friendly text. For example:

> **Blocked — required arena differs**  
> Host requires `Neon Foundry 1.3` (`a84f…`), but the client has version `1.2`
> (`7bc1…`). Update Neon Foundry from its listed source, then choose Re-check.

The UI should lead with the friendly explanation. Stable codes and shortened
hashes belong in expandable details and the copied report.

## First implementation

The first usable version is deliberately narrow:

- A versioned handshake message in the existing LimelightMP session setup path.
- LimelightMP payload and protocol compatibility checks.
- A host-authored required-mod manifest.
- Stable identifier, version and SHA-256 comparison for required items.
- **Ready**, **Warnings**, and **Blocked** result presentation in Limelight.
- Exact, human-readable mismatch rows with expected and detected values.
- A privacy-redacted **Copy report** action.
- A **Re-check** action that rebuilds local inventory instead of reusing stale
  results.
- Strict size, timeout, authentication and schema validation.

Version one does not automatically download, install, enable, disable, reorder,
or remove mods. It also does not attempt to solve every harmless cosmetic
difference before the basic required-content check is trustworthy.

## Later phases

After the first version is proven:

- Add Stagehand runtime and active-mod comparison.
- Add character/model, song/playlist and arena-aware rules.
- Add dependency graphs and gameplay-setting declarations.
- Allow a small compatibility profile to be exported or imported after explicit
  player confirmation.
- Offer author-provided Nexus or source links for missing content.
- Consider a user-confirmed compatibility pack that contains policy and source
  references only, unless every included file is explicitly redistributable.

No phase may silently redistribute copyrighted mods or game assets. Limelight
should guide players to legitimate sources and let them confirm every
installation or configuration change.

## Proposed manifest shape

The eventual wire format can evolve, but the logical model should remain small
and explicit:

```text
schemaVersion
sessionNonce
gameBuild
limelightMpVersion
protocolVersion
items[]
  id
  category
  policy
  version
  sha256
  dependencies[]
  sourceUrl (optional)
gameplaySettings{}
```

The authenticated session nonce binds the manifest to the current host/join
attempt. Diagnostic reports replace it with a redacted session identifier.

## Non-goals

Handshake is not a mod marketplace, archive-sharing service, anti-cheat system,
DRM layer, general PC inventory scanner, or guarantee that two arbitrary mods
will behave correctly together. Its job is narrower: find known compatibility
differences before joining and explain them well enough that two friends can fix
their setup without guesswork.
