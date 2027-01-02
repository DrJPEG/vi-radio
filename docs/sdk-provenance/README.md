# ps5-payload-sdk v0.50 + FW 14.23/14.40/14.42 CRT provenance

Rescued from `C:\Users\Carson\AppData\Local\Temp\opencode\ps5-payload-sdk-v0.50\`
on 2027-01-01 so the pinned-offset CRT rebuild of the SDK toolchain stays auditable
even if the Temp folder is cleaned. No binaries are stored here; the manifests below
carry the hashes needed to verify or restore the toolchain.

## Restore / verify hashes for `target/lib/crt1.o`

| Build | Size | SHA256 |
|---|---|---|
| Official v0.50 CRT (restore target) | 124576 bytes | `A864FF735AA5DF55B99BF7B4FC0641D253B186BC06EE05FD87E2F7372FD79B14` |
| Current pinned rebuild (v0.50 CRT + `crt/kernel.c` @ `dfcd88c`) | 124664 bytes | `36D4ED68027E26D7CB44B8E84C5E9DB99F4AE8C04BA49689ADDF5A45E21D9389` |

To roll back the toolchain, replace `target/lib/crt1.o` with the official
v0.50 object and confirm its SHA256 equals
`A864FF735AA5DF55B99BF7B4FC0641D253B186BC06EE05FD87E2F7372FD79B14`.
The official `crt1.o` itself is not in this folder (the upstream v0.50 SDK zip
contains it); the hashes are the source of truth.

## Files

| File | What it is |
|---|---|
| `crt-fw14-provenance.txt` | Main provenance record: upstream commit/tag IDs, the three pinned offset commits (`6dfb63e` FW 14.23, `d981b98` FW 14.40, `dfcd88c` FW 14.42), the offset block they join, excluded upstream commits, minimal-diff build method and the hashes/sizes above. |
| `upstream-fw14-kernel.patch` | The exact diff applied to `crt/kernel.c` (three added `case` labels) relative to v0.50. |
| `target-lib-v0.50.sha256.txt` | Full SHA256 manifest of `target/lib/` before the CRT rebuild (official v0.50). |
| `target-lib-fw14.sha256.txt` | Full SHA256 manifest of `target/lib/` after installing the pinned rebuild. |
| `target-lib-changes.txt` | Manifest diff: only `crt1.o` changed (old/new size and SHA256). |
| `rollback-v0.50.txt` | Rollback record written before the CRT change; notes the original object path and the backup copy. |
| `crt-fw14-build.log` | Log of the `make -j1 -C crt crt1.o` build of the pinned CRT. |
| `build_all-fw14.log` | Log of the canonical `build_all.ps1` run with the pinned CRT (exit 0, all static verifiers passed). |
| `crt1-fw14-installed-disasm.txt` | Disassembly of the installed pinned `crt1.o`, showing the 14.00/14.10/14.20/14.22/14.23/14.40/14.42 cases and zero `0x14300000` hits. |
| `linked-fw14-disasm.txt` | Disassembly of the linked FW14 payload, same case checks. |

Note: `rollback-v0.50.txt` and the provenance record mention Temp paths
(`...\ps5-payload-sdk-v0.50\crt1-v0.50.o`) that are not kept in this repo; use the
hashes above with a fresh official v0.50 SDK if the binary needs to be restored.
