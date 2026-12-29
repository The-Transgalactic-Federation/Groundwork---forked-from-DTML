# How startup works

1. Read the [list of places](GAME_VERSIONS.md) for this version of the game. Without one, stop here and leave the game alone. Then read the loader options. Discover folders and ZIPs. A cached ZIP is unpacked again when it changes.
2. Route machine wrappers to the game's local profile folders. Validate loader manifests and resolve folder dependencies. See [format and order](MOD_FORMAT.md).
3. Collect replacement paths, compose text edits and install packaged sites. Enable file interception only if there are replacement paths.
4. Write the startup plan to `mods/modloader.log`. With no native plugins or optional features, gameplay integration stays inactive. Otherwise prepare requested services on a recognized game build.
5. A worker handles player notices and native DLL loading. The loader never replaces itself with a DLL from a mod.

The player still installs one DLL. Feature switches control runtime work. Discovery and file preparation run synchronously during DLL attach so the game's first reads see replacements. Large ZIPs and machine verification can add startup time. The release has no frame-rate or loading-time claims.

## Maintainer checks

From the repository root, build first with `build.bat`. Run `tests\run.bat` for isolated tests using a temporary profile.

*Changed for Groundwork, from veilednet's original (MIT).*
