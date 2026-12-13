# KiddOS development instructions

## Product and repository boundaries

- `main` is the authoritative single-player KiddOS baseline.
- Keep unfinished Factory and Media Manager changes on reviewed, separate
  branches until their acceptance criteria are complete.
- Keep Retro Pixel Pocket Foundation in its independent repository.
- Multiplayer is retired from active product development. Preserve its
  historical branches and do not add it to the product without a new owner
  decision.

## Hardware and release safety

- Blue and Purple are finished Christmas consoles and are completely off
  limits. Never connect to them, inspect them, deploy to them, or use them for
  tests.
- Green is the future hardware regression target. Do not connect to or deploy
  to Green unless the task explicitly authorizes the operation and its safety
  steps.
- Host-side tests and builds are allowed when requested. They do not establish
  physical acceptance.
- Do not build a full firmware image, write an SD card, change networking, or
  deploy software without explicit authorization for that operation.
- Keep credentials, device identities, personal content, and private user
  details out of GitHub issues, documentation, manifests, and releases.
- Do not publish release artifacts until source, assets, firmware, and
  redistribution obligations have been reviewed and cleared.

## Engineering and acceptance

- Preserve existing behavior and rollback paths unless a confirmed defect
  requires a narrow, reviewed change.
- Run focused host regression tests and applicable existing suites. Record
  unresolved tests and physical checks explicitly.
- Keep generated binaries, personal media, and investigation-only artifacts
  out of commits.
- Commit, merge, push, or organize GitHub only when the user authorizes it.
- For a Green hardware handoff, start from the reviewed `main` commit recorded
  in the current consolidation report and complete Green's identity, storage,
  recovery, and rollback baseline before exercising new development branches.

## Historical Christmas evidence

Christmas source, build, and acceptance records are historical evidence. Exact
deployed binary provenance is not a requirement for future development. Do not
infer current hardware state from a source commit or a host-built artifact.
