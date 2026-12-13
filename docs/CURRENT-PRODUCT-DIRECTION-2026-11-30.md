# Current KiddOS product direction

_Updated December 13, 2026._ This document supersedes earlier roadmap and
phase-gate statements.

## Product scope

KiddOS is a single-player handheld experience for games, movies, music,
television, and parent-controlled content. The native frontend owns content
visibility, navigation, playback, and Parent Center behavior. Story and
audiobook playback changes from December 12 are included in the current source
baseline; host regression results and physical acceptance are recorded
separately.

Multiplayer development is retired from the active product direction. The
unfinished implementation and research branches remain preserved as historical
work; they are not part of the single-player baseline or its release scope.

## Product boundaries

- **KiddOS UI/runtime** owns what the child can see, how content is selected,
  and how games and media launch or play.
- **Media Manager** imports and organizes content on the storage card and
  manages associated artwork. It does not decide content visibility or
  launch behavior. Its unfinished work remains in this repository on separate
  branches for review.
- **Foundation** remains an independent project for reusable hardware and
  operating-system platform work. KiddOS releases should record compatible
  Foundation inputs without merging its history into KiddOS.
- **Factory tools** produce content-free outputs from pinned, explicitly
  supplied inputs. They must exclude personal media, credentials, device
  identities, and proprietary inputs that lack redistribution rights.

## Development and acceptance

Use host regression tests for each reviewed source change. Green is the
recommended target for future hardware regression and acceptance after its
identity, storage, recovery, and rollback baseline has been recorded. The
finished Christmas consoles are frozen references and are not development
targets.

Do not treat a host build or test as physical acceptance. Keep deployment,
firmware, and full-image work outside a source-only consolidation unless
separately planned and reviewed.

## Active backlog

The ordered backlog is maintained in
[`DEVELOPMENT-ROADMAP-2026-12-13.md`](DEVELOPMENT-ROADMAP-2026-12-13.md) and
tracked in GitHub milestones and issues. Earlier roadmap files are historical
records and do not define current product scope.
