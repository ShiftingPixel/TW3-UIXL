# Changelog

## 1.0.1 (unreleased)

- The load order follows the game's rules exactly (taken over from Smooth UI Remastered, with its author's permission): folders whose names do not start with `mod` (such as `~modFoo`, disabled by a mod manager) are ignored, `Enabled=false` disables a mod, a section without a valid `Priority` still counts as listed, and a repeated section keeps its first values. Before, a disabled mod could become the base of a UI file
- Bundles without a `metadata.store` next to them are ignored, as the game does
- The report warns about `mods.settings` sections the game ignores, and when it is unknown whether the game reads UIXL's result
- `"*"`: a key that does not fit some files (the member is missing there) leaves only those files out, with a `[*]` line in the report. It is an error only when it fits none of them
- `uixl-cli` reads `GAME` and `FFDEC` from `local_paths.json`
- `tools\paths.py` prints what it found and writes `local_paths.json` when there is none
- `uixl-cli.exe` is on every GitHub release, built by GitHub from the release's source, with its SHA-256 and a build attestation
- `plugin\build.bat cli` builds only the CLI, which needs no TW3SE SDK
- Docs: how to get the CLI (Getting started), `uixl-cli new`, writing code that works at any frame rate

## 1.0.0

- Initial Release
