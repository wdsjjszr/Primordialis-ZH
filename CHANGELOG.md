# PrimordialisZH changelog

## 0.2.4 — 2026-11-24

- Normalized Chinese punctuation in wrapped text to avoid dropped half-width parentheses.
- Fixed Latin letters and numbers using stale atlas coordinates after the font atlas is replaced.

## 0.2.3 — 2026-11-24

- Synced the standard translation table from the game's `translations_zh_CN_new.tsv`.
- Fixed Unicode filesystem paths, translation fallback merging, and the PowerShell `-File` controller path.
- Reduced the font atlas to R8, added small-size oversampling, and aligned glyph quads with UV extents.
- Added CJK punctuation-aware soft breaks, per-character unknown-glyph fallback, and Latin-1 accent fallback.
- Added validated build-symbol addresses, safe hook fallback, cached draw tables, and guarded font-bridge reinitialization.
- Added translation linting, a game text model test, Release packaging, and current architecture documentation.
- Updated the modified static font's primary family name to `Primordialis Sans` under OFL-1.1.
