# Contributing to AgIsoVirtualTerminal

See [BUILDING.md](BUILDING.md) for how to build the project and run the unit tests.

These rules apply to new and changed code. Some older code doesn't follow them yet. Please don't rewrite it in an unrelated pull request.

## Before you start

- **Check the standard.** For anything that changes how the VT behaves on the bus or shows an object pool, read the matching part of ISO 11783 (the virtual terminal is part 6) and name the clause in the pull request, for example "ISO 11783-6, J.5". If you don't have access to the standard, say so in the pull request. It is copyrighted, so refer to it, but don't copy its text or tables here.
  *Why:* implements from many manufacturers rely on the standard, and what works with one of them can break another.
- **Look for related issues.** Search the [open issues](https://github.com/Open-Agriculture/AgIsoVirtualTerminal/issues?q=is%3Aissue+is%3Aopen) first, then the [closed ones](https://github.com/Open-Agriculture/AgIsoVirtualTerminal/issues?q=is%3Aissue+is%3Aclosed), and link what you find in the pull request: `Closes #123` if it solves the whole issue, `Part of #123` if it solves only some of it.
  *Why:* an issue often has logs, object pools or earlier decisions that help, and a closed one shows what was already tried.

## Code

- **No anonymous namespaces.** Make helper functions members of the class that uses them, and `static` only if they use no state of the object. Constants can stay at namespace scope as `constexpr`, without `static`.
  *Why:* helpers that are members are easier to find and share between components, and it matches AgIsoStack++. A namespace-scope `constexpr` already has internal linkage.
- **No long lambdas.** Keep a lambda to a short capture and a single call to a named function.
  *Why:* a named function is easier to read, review and debug than a block of code inside another call.
- **No new hard-coded UI colours.** Use the `LookAndFeel` colours (`findColour()`) or the colours of the object pool.
  *Why:* the VT stays consistent when features don't each bring their own palette.
- **Short comments.** One short clause is usually enough. Explain why, not what the code already says.
  *Why:* long comments are slow to review and go out of date.

## Before you push

Run both formatters. CI checks them on every pull request ([linting.yml](.github/workflows/linting.yml)).

*Why:* other versions can format the same code differently, so use the ones CI uses: clang-format 16 and the latest cmake-format.

```
pip install "clang-format==16.*" cmake-format pyyaml
git ls-files "*.cpp" "*.hpp" "*.h" | xargs clang-format -i
git ls-files "*CMakeLists.txt" | xargs cmake-format -i
git ls-files "*CMakeLists.txt" | xargs cmake-lint
```

On Windows, run these in Git Bash.

## Pull requests that change the UI

Show before and after images in the pull request. For masks and other object pool content, render the same pool from `main` and from your branch with [vt-render](tools/vt-render/README.md), on the same machine. It doesn't draw the VT's own menus and dialogs, so use screenshots for those.

*Why:* reviewers can see what changed without building both versions, and unintended changes show up too.
