# Glitcharoo publication preparation review

12 December 2026. Glitcharoo is the selected name for the future public GitHub
repository. This review records the local documentation and ignore-rule
preparation. The repository has not been published. The root MIT license is
present for project-owned code; the treatment of historical evidence remains
open.

## Checked state

| Area | Finding | Publication action |
| --- | --- | --- |
| Repository root | The project has a root [MIT LICENSE](LICENSE) and [component-scoped upstream notices](THIRD_PARTY_NOTICES.md). A local `main` branch is initialized with `origin` set to `anoane/glitcharoo`; no commit or push has been made. Vendored CMSIS/Pico dependencies have their own license files. | Review the complete staged tree before the first commit and public push. |
| GitHub destination | GitHub CLI is authenticated as `anoane`; `anoane/glitcharoo` does not yet exist or is not visible to that account. The token remains in macOS Keychain and was not read during this review. | Create the public repository after the staged tree passes publication checks, then push `main`. |
| Passive inventory portability | [The pinned passive inventory](passive/evidence/inventory.json) is a snapshot of this local workspace: it hashes 6,702 files, including roughly 5,122 generated or ignored paths. Its checker also traverses `.git`. A fresh public checkout would fail its byte-exact drift check. `passive/evidence/checks.json` pins the checker and its tests, so altering them needs a new, explicit passive evidence verification. | Keep the P1 checker and evidence immutable. Use a separate Git-index check of the staged public tree. |
| Generated files | The working tree is about 232 MB; the staged candidate is about 95 MB. Three Pico `build-*` directories alone were about 30–31 MB each; Python caches, a root Cppcheck `.ctu-info` file and a compiler dump were present. | `.gitignore` excludes generated build directories, caches, debugger symbols, compiler dumps and analysis byproducts. Keep reviewed binaries and qualification records that are intentional evidence. |
| External local links | The **20 links** to sibling historical workspaces were converted to plain provenance references. A repository-wide Markdown scan now finds **zero** links that resolve outside this folder. | Verify the staged Markdown links again before pushing. |
| Local paths in records | A targeted scan found 124 candidate files containing `/Users/` paths, 118 in qualification evidence. | These paths are build provenance. If redacting evidence later, update its manifests and hashes together; do not silently alter checked records. |
| Bench identifiers | A targeted scan found serial fields in 106 candidate files, 101 in qualification evidence. | The published evidence makes this fixture traceable. These hardware identifiers are not login credentials. |
| Credential-pattern check | A targeted source/evidence search found no common OpenAI/GitHub/AWS key or PEM private-key fingerprints. Gitleaks 8.30.1 scanned about 44.6 MB of staged text and reported **no leaks**; binary firmware/evidence files remain outside that text scan. The GitHub Keychain token was not read. | Repeat the staged Gitleaks scan after final staging and check the Git index for ignored files, symlinks and submodules. |
| Licensing of images | Both V4.3 HTML pages, three data files, nine original SVG exports and nine PNG renderings are byte-exact copies of the local hardware project. Four additional standalone SVGs were extracted from those pages. | Keep the provenance table in the hardware archive and verify ownership/redistribution rights before publishing. |

The [firmware capability reference](board-a/firmware/README.md) already
separates installed, historical, source-tested and synthetic evidence. The
[qualification record](qualification/development-20261212/SOFTWARE_QUALITY.md)
and [inventory ledger](passive/evidence/inventory.json) contain the earlier
source/artifact fingerprints. The passive ledger is historical local-workspace
evidence; it is not a portable Git-clone gate. Use the reviewed Git index for
the public source-tree check.
