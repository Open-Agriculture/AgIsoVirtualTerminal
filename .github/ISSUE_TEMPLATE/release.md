---
name: Release
about: Checklist for publishing a new version
title: "Release X.Y.Z"
labels: ""
assignees: ""
---

Tick the boxes as you go and close this issue when the release is out.

## Before the release
- [ ] Merge the open Weblate translations PR
- [ ] The AgIsoStack++ pin in `cmake/FindCAN_Stack.cmake` is the wanted commit on its `main`, not a PR branch or a fork
- [ ] Bump `VERSION` in `CMakeLists.txt` in its own PR (the Android version is taken from it)
- [ ] CI is green on `main`: Windows, macOS, Ubuntu, the deb checks, Android and vt-render
- [ ] Bench-test the `main` build on real hardware: the CAN adapters at hand, a few working sets, and the Android app

## Release
- [ ] Write the release notes: new features, fixes, and anything that changes for users
- [ ] Push an annotated tag from the up-to-date `main`: `git tag -a X.Y.Z -m "X.Y.Z"`, then `git push origin X.Y.Z`. The release page would make a lightweight one, which `git describe` skips, so the version shown in the app would be wrong
- [ ] Create the GitHub release from that tag, with the title `AgIsoVirtualTerminal X.Y.Z`
- [ ] The Release workflow attached all packages: Windows `.exe`, macOS `.dmg`, Ubuntu `.deb`, Linux `.AppImage`, `vt-render` for Windows and the signed Android `.apk`
- [ ] Install one package and check that the About menu shows the new version

## After the release
- [ ] Announce it on Discord and Telegram
