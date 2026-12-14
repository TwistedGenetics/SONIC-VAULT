# Claude instructions for Sonic Vault

Read AGENTS.md (same rules, repeated here) and docs/phase-0/ before changing anything.

1. **Source audio is read-only.** Only `sv_files` may write inside a registered library, and only for an explicit, user-confirmed command. Tests hash every fixture before and after.
2. **Non-destructive by default.** Edits are recipes; recipes are immutable and content-addressed; renders are pure functions of (source, recipe, settings).
3. **The audio thread** never locks, allocates, frees, touches disk, database, network or ML. Verify with hooks and TSan, not by inspection alone.
4. **User data wins.** Automatic analysis never overwrites `user_confirmed`, `user_override`, locked or rejected values.
5. **No invented claims.** Accuracy, performance and quality statements need a recorded measurement (commit, environment, method). Missing data is ERROR, never PASS (DSP-Lab rule).
6. **Licences first.** Every dependency and model goes into `docs/registers/` before merge. No GPL/AGPL/non-commercial code or weights without an approved commercial licence.
7. **Reuse with provenance.** Code from Paula's Revenge or other Twisted Genetics repositories is copied with a header naming the source repo, path and commit. Those repositories are not modified without explicit authorisation.
8. **GUI fidelity.** Implement the approved design specification; discuss major deviations before building them; screenshot baselines change only with approval.
9. **Small, reviewable commits** on branches with pull requests; ADR for every significant decision; never silently change approved requirements.
10. **Parallel development, gated integration** (owner authorisation of 1 December 2026, D-29). Independent work on later phases proceeds in parallel streams ([docs/parallel/PLAN.md](docs/parallel/PLAN.md)): one branch and worktree per stream, the module ownership register, the lead as single schema and migration owner. What stays gated: nothing reaches a beta, `main` or a release without the owner's approval, and each phase's exit criteria ([docs/phase-0/12](docs/phase-0/12-development-roadmap.md)) are still reviewed by the owner before that phase is accepted.
11. **Recover from the record, not from memory.** Read `STATUS.md` first; it names the latest checkpoint (currently [docs/parallel/HANDOVER-2026-12-13.md](docs/parallel/HANDOVER-2026-12-13.md)). Work in progress is preserved on `handover/<date>/<stream>` branches: never delete or reset them or any stream branch; they are untested and are not merged as they are.
12. **Music Production Protection and build budget** (owner, D-48 to D-50; TG-Development policies). Nothing is built, run or installed on the owner's computers without the owner's explicit permission; development builds run only in the agent's cloud workspace and GitHub Actions. GitHub Actions minutes are limited: `[skip ci]` on docs-only commits, no speculative full-matrix runs, ask before more than about ten extra jobs. TG-Development is not modified from this project.
13. **Untouched validation data.** A method revision is judged only by a dataset committed before it, never used in development, run once and recorded (currently fresh9, to be verified untouched before use). Synthetic results are never presented as real-world accuracy. Failing gating tests stay gating.
