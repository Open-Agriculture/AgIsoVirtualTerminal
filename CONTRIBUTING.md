# Contributing to AgIsoVirtualTerminal

See [BUILDING.md](BUILDING.md) for how to build the project and run the unit tests.

These rules apply to new and changed code. Some older code doesn't follow them yet. Please don't rewrite it in an unrelated pull request.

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
