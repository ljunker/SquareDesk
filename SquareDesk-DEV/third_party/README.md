# third_party

Code in this directory is **not ours**. We did not write it, and we do not edit
it. That is the whole point of the directory: the rule is mechanical, so nobody
has to remember which files are vendored (see issue #1748).

The same rule applies to `SquareDesk-DEV/test123/third_party/`, which holds the
vendored files that have to sit next to the app sources.

| Directory | What it is | Version | Upstream |
|---|---|---|---|
| `sdlib/` | Sd, the square dance choreography engine | see `update_sd.sh` | Bill Ackerman -- https://challengedance.org/sd/ |
| `taglib/` | ID3 / audio metadata library | 2.0.2 | https://github.com/taglib/taglib |
| `kfr/` | DSP library, used for our filters | 6.2.0 | https://github.com/kfrlib/kfr |
| `qpdfjs/` | PDF.js viewer wrapper | | https://github.com/yshurik/qpdfjs |
| `libJUCEstatic/` | Projucer project for a static JUCE library (Linux build); JUCE itself is not vendored, see `../juce-install` | | https://juce.com |
| `Taminations/` | Dance animation web app, vendored as `web.zip` | see `update_taminations.sh` | https://github.com/bradchristie/taminations-flutter |

The version is the one the vendored tree says it is (`kfr/include/kfr/kfr.h`,
`taglib/taglib/toolkit/taglib.h`). Update the table when you update a library.

## Trimmed copies

The copies hold what the build needs, not the whole upstream repository (issue #13).
Removed, because nothing here builds or ships them:

- `kfr/`: `tests/` (over 300 sample data files), `docs/`, `img/`, `examples/`,
  `tools/`, `dspplot/`, `ci/` and the upstream maintenance scripts. KFR's
  `CMakeLists.txt` only reads the first five with `ENABLE_TESTS=ON`, which we never set.
- `taglib/`: `tests/` and `examples/`, read only with `BUILD_TESTING` / `BUILD_EXAMPLES`.

When you update one of them, remove the same directories from the new tree.

Git submodules were considered and not used: the macOS instructions build from the
"Download ZIP" archive, which does not contain submodules.

Our own build files inside these trees are not upstream's and survive an update only if
you keep them: `kfr/create-kfr-lib`, `taglib/taglib/taglib.pro`, `sdlib/sdlib.pro`.

## Updating one of these

Two of them have update scripts that do the whole job, including fetching
upstream and writing a commit message:

- `sdlib/update_sd.sh`
- `Taminations/update_taminations.sh`

For the rest, replace the tree wholesale rather than patching it in place. If a
local change is genuinely unavoidable, say so in the commit message, because the
next update will silently drop it.

## Exceptions

`SquareDesk-DEV/test123/themes/Themes.qss` is **ours**, despite being a QSS file
of the kind that often is not. It is not in here, and it should not be.
