# LimelightMPNative

This UE4SS C++ mod exposes the local controller state used by LimelightMP's
authenticated relay and keeps client input in the vanilla Chuckles couch slot.

Run `..\Bootstrap-Dependencies.ps1` once from the component root, then run
`Build-Native.ps1`. The packaged `main.dll` is written beneath `Build`, which is
ignored by Git.

The build is pinned to UE4SS commit
`c2ac246447a8bcd92541070cb474044e7a2bbbe6`.
