# Agent guidelines for SquareDesk

Everything a contributor needs, human or not, is in [CONTRIBUTING.md](CONTRIBUTING.md):
building, where the code is, tests and CI, debugging and conventions.

Two points from it that matter most for automated work:

- Before spending long on a crash or hang, especially at quit time, read
  [SquareDesk-DEV/ASAN.md](SquareDesk-DEV/ASAN.md) and build with AddressSanitizer.
- Planning and design notes made while working go into a `history/` folder, not the
  repository root.
