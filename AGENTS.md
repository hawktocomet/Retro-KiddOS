# KiddOS release worktree instructions

## Working scope

- Work in this Christmas release worktree. Preserve the original development worktree, all existing changes, multiplayer research, recovery images, stock firmware inputs, and generated release candidates.
- Blue is the only development device. Use the persistent SSH alias `kiddos-blue` (canonical endpoint `root@192.168.0.89`) through the local `KIDDOS_DEVICE` environment variable for device operations. If the alias is unavailable, use the same explicit endpoint. Leave Purple and Green untouched.
- Do not build a full firmware image, reboot Blue, modify its kernel or wireless driver, change the network, or perform physical SD-card operations without separate authorization.
- Prefer narrow product fixes and incremental component builds. Before deployment, record the current file/service state, retain rollback, verify SSH, then checksum the installed component and confirm core services and storage health afterward.
- Keep unattended playback silent or hardware-muted. Do not report automated evidence as physical acceptance.

## Physical acceptance workflow

For ordinary functionality review, do not guide the product owner through individual button presses or ask for a `Ready` / `Playing` / `Home` confirmation after each action. Complete the authorized implementation, regression tests, component build, incremental deployment, checksum verification, and passive device-health checks first. Then provide one consolidated handoff with the change summary, verification results, expected behavior, limitations, and a short list for the owner to evaluate freely. The owner evaluates the experience independently and returns consolidated feedback. Leave Blue available in normal KiddOS Home and avoid interrupting the owner during evaluation.

Individual coordination is reserved for cases where it is necessary for hardware safety, destructive operations, controlled diagnostic reproduction, or another consequential action requiring explicit approval. Passive, bounded diagnostics may run during owner evaluation when they do not interrupt device use.

For Music Pocket Mode, coordinate with the owner before any physical power-switch test. Do not use unattended playback or leave Blue with its display powered down; verify display restoration before handing the device back.

## Release quality

- Preserve existing behavior and rollback paths unless a confirmed defect requires a narrow change.
- Run the focused regression tests and applicable existing suites. Record physical tests as pending until the owner supplies consolidated feedback; do not repeat accepted checks without evidence of a new defect.
- Keep the current project handoff and Phase 2 acceptance status current. Call out unverified behavior and remaining release gates explicitly.
- Commit only when explicitly requested, after reviewing all staged, unstaged, and untracked changes and excluding private, generated, and investigation-only artifacts. Keep implementation commits coherent and do not merge or publish without authorization.
