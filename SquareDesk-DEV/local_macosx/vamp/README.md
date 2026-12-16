# VAMP binaries for the macOS app bundle

`deploy_macos.pri` copies `cleanVAMPfiles/vamp-standalone/` into `SquareDesk.app/Contents/MacOS`.
SquareDesk runs `vamp-simple-host` with these plugins for beat, bar and section detection.

These are the only prebuilt binaries in the repository that the build needs. They are
ARM64 (the plugins are universal), with their install names rewritten to `@rpath` and
signed ad hoc, so they work inside the bundle without Homebrew.

## Where they come from

| File | Source |
|---|---|
| `vamp-simple-host` | built from [vamp-plugin-sdk](https://github.com/vamp-plugins/vamp-plugin-sdk) against Homebrew's libsndfile |
| `qm-vamp-plugins.dylib` | [Queen Mary Vamp plugins](https://vamp-plugins.org/plugin-doc/qm-vamp-plugins.html) |
| `segmentino.dylib` | [Segmentino](https://vamp-plugins.org/) |
| `libsndfile.1.dylib` | Homebrew `libsndfile` |
| `libFLAC.14.dylib` | Homebrew `flac` (libFLAC 1.5.0) |
| `libmp3lame.0.dylib` | Homebrew `lame` (3.100) |
| `libmpg123.0.dylib` | Homebrew `mpg123` |
| `libogg.0.dylib` | Homebrew `libogg` |
| `libopus.0.dylib` | Homebrew `opus` (1.5.2) |
| `libvorbis.0.dylib`, `libvorbisenc.2.dylib` | Homebrew `libvorbis` (1.3.7) |

`cleanVAMPfiles/vamp-standalone.sha256` holds the checksums of the committed files.

## Size of the repository

Every version of these files ever committed stays in the Git history, so a full clone
downloads all of them (issue #12). Moving them to Git LFS would keep future versions out
of the history, but GitHub does not accept new LFS objects pushed to a public fork, so
they stay plain files. A shallow clone (`git clone --depth 1`) avoids the old copies.

Check the files with `cd cleanVAMPfiles/vamp-standalone && shasum -a 256 -c ../vamp-standalone.sha256`.

### Removing the old copies from the history

Removing the old versions means rewriting `master`, which changes every commit hash and
needs a force push; every existing clone and fork then has to be re-cloned. If that is
wanted (needs `git-filter-repo`):

```
git clone https://github.com/ljunker/SquareDesk.git squaredesk-rewrite
cd squaredesk-rewrite
cp -R SquareDesk-DEV/local_macosx/vamp/cleanVAMPfiles /tmp/vamp-current
git filter-repo --force --invert-paths \
    --path SquareDesk-DEV/local_macosx/vamp/cleanVAMPfiles/vamp-standalone \
    --path SqViewCueSheets_2017.03.14.zip
cp -R /tmp/vamp-current/vamp-standalone SquareDesk-DEV/local_macosx/vamp/cleanVAMPfiles/
git add SquareDesk-DEV/local_macosx/vamp/cleanVAMPfiles/vamp-standalone
git commit -m "Add the current VAMP binaries again"
git remote add origin https://github.com/ljunker/SquareDesk.git
git push --force origin master
```

This keeps one copy of the current binaries and removes the 2017 cuesheet zip.

## Updating them

On an ARM Mac with those Homebrew packages installed:

```
./getnewVAMPfiles        # copies the inputs into cleanVAMPfiles/ (not committed)
cleanVAMPfiles/doit2     # rewrites install names, signs, fills vamp-standalone/,
                         #   and rewrites vamp-standalone.sha256
```

Commit `vamp-standalone/` and `vamp-standalone.sha256` together. The unprocessed inputs
in `cleanVAMPfiles/` stay out of Git (see `.gitignore`); they used to be committed as
well, doubling the size of every update (issue #12).
