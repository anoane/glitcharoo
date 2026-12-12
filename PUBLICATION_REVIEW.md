# Glitcharoo initial public release review

12 December 2026. [Glitcharoo](https://github.com/anoane/glitcharoo) is public
under the `anoane` account with `main` as its default branch. This review
records the first push, its staged-tree checks and remaining evidence limits.
The root MIT license covers project-owned code; the treatment of historical
evidence remains open.

## Checked state

| Area | Finding | Follow-up |
| --- | --- | --- |
| Repository root | The project has a root [MIT LICENSE](LICENSE) and [component-scoped upstream notices](THIRD_PARTY_NOTICES.md). The first 1,582 regular files were committed and pushed on `main`; vendored CMSIS/Pico dependencies retain their own license files. | Keep future changes within the reviewed source and evidence scope. |
| GitHub destination | GitHub CLI authenticated as `anoane`; the public `anoane/glitcharoo` repository was created and `main` pushed. The token remained in macOS Keychain and was not read. | Check remote commit identity after each push. |
| Passive inventory portability | [The pinned passive inventory](passive/evidence/inventory.json) is a snapshot of this local workspace: it hashes 6,704 files, including roughly 5,122 generated or ignored paths. Its checker also traverses `.git`. A fresh public checkout would fail its byte-exact drift check. `passive/evidence/checks.json` pins the checker and its tests, so altering them needs a new, explicit passive evidence verification. | Keep the P1 checker and evidence immutable. Use a separate Git-index check of the staged public tree. |
| Generated files | The working tree is about 232 MB; the staged candidate is about 95 MB. Three Pico `build-*` directories alone were about 30–31 MB each; Python caches, a root Cppcheck `.ctu-info` file and a compiler dump were present. | `.gitignore` excludes generated build directories, caches, debugger symbols, compiler dumps and analysis byproducts. Keep reviewed binaries and qualification records that are intentional evidence. |
| External local links | The **20 links** to sibling historical workspaces were converted to plain provenance references. A staged Markdown scan found **1,199** relative links with no missing, ignored or outside-tree target. | Preserve link checks for later changes. |
| Local paths in records | A targeted scan found 124 candidate files containing `/Users/` paths, 118 in qualification evidence. | These paths are build provenance. If redacting evidence later, update its manifests and hashes together; do not silently alter checked records. |
| Bench identifiers | A targeted scan found serial fields in 106 candidate files, 101 in qualification evidence. | The published evidence makes this fixture traceable. These hardware identifiers are not login credentials. |
| Credential-pattern check | A targeted source/evidence search found no common OpenAI/GitHub/AWS key or PEM private-key fingerprints. Gitleaks 8.30.1 scanned about 44.6 MB of staged text and reported **no leaks**; binary firmware/evidence files remain outside that text scan. The Git index contained no ignored files, symlinks or submodules. The GitHub Keychain token was not read. | Repeat the staged scan for future public changes. |
| Licensing of images | Both V4.3 HTML pages, three data files, nine original SVG exports and nine PNG renderings are byte-exact copies of the local hardware project. Four additional standalone SVGs were extracted from those pages and published at the user's direction. | Keep the provenance table in the hardware archive; ownership/redistribution rights were not independently documented. |

The [firmware capability reference](board-a/firmware/README.md) already
separates installed, historical, source-tested and synthetic evidence. The
[qualification record](qualification/development-20261212/SOFTWARE_QUALITY.md)
and [inventory ledger](passive/evidence/inventory.json) contain the earlier
source/artifact fingerprints. The passive ledger is historical local-workspace
evidence; it is not a portable Git-clone gate. Use the reviewed Git index for
the public source-tree check.
