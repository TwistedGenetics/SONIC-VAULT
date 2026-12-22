# Owner direction, 22 December 2026, 11:11 (D-56)

Recorded verbatim as received (pasted attachment). Nothing below is edited.

---

SONIC-VAULT — Continuous Development and Beta Delivery

1. Owner direction

I am concerned that development repeatedly appears to stop and requires me to issue further continuation prompts.

The immediate objective is to deliver SONIC-VAULT 0.2.0 Integrated Beta Test 1, not to continuously expand the engineering review process or introduce additional development stages.

Continue all authorised work without repeatedly requesting permission to proceed.

2. Investigate development interruptions

Establish and report the actual reasons for the repeated interruptions, distinguishing between:

* Claude account usage or spending limits.
* Cloud workspace restarts.
* Session termination or context limits.
* Build queue delays.
* Agent completion.
* Engineering approval dependencies.
* Owner approval dependencies.
* Deliberate worker suspension.

Do not describe development as running if no active work is taking place.

3. Continuous development protocol

The lead coordinator must:

* Automatically assign the next authorised task when a worker finishes.
* Resume from existing checkpoints following an interruption, whenever the environment permits.
* Continue independent work while individual decisions are outstanding.
* Avoid stopping the entire project because one feature is blocked.
* Maintain a prioritised queue of actionable engineering tasks.
* Escalate genuine blockers instead of repeatedly reporting the same outstanding issues.

Do not require a new owner prompt to continue work that has already been authorised.

If the platform prevents automatic continuation, explain the limitation and provide one exact resume instruction.

4. Adaptive resource management

Continue using the adaptive development model D-53.

* Normally operate with one or two active workers during beta stabilisation.
* Temporarily activate additional workers only when justified.
* Preserve all existing branches, worktrees and checkpoints.
* Avoid unnecessary documentation duplication.
* Batch related changes into meaningful integration checkpoints.
* Avoid duplicate GitHub Actions runs.
* Respect all existing spending limits and Music Production Protection.

5. Engineering priorities

Complete the essential work already identified:

1. ClipLoader stability and thread-safety verification.
2. Database migration protection and recovery.
3. SQLite 3.55.0 independent acceptance evidence.
4. Export transaction integrity.
5. Correct and consistent dither behaviour.
6. Essential GUI and workflow corrections.
7. Cross-platform integration testing.

The recently reported database migration and export corrections must be preserved and included in the next appropriate integration build.

Do not weaken acceptance criteria or conceal failed tests.

6. Control beta scope

Do not delay the initial integrated beta unnecessarily for advanced functionality that is not required for meaningful owner testing.

Prepare a clearly defined proposed beta scope, including:

* Fully available functionality.
* Experimental functionality.
* Temporarily unavailable functionality.
* Known limitations.
* Deferred roadmap features.

Keep all approved features on the roadmap.

Any changes to previously approved beta scope require my approval.

7. Streamline independent review

Complete Independent Engineering Review 04 as one consolidated package.

ChatGPT remains the independent engineering authority, but do not create unnecessary sequential approval stages for unrelated engineering work.

Submit completed evidence as soon as it is ready while continuing other authorised tasks.

Do not assume independent acceptance until ChatGPT has issued its verdict.

8. Owner decisions

Present the eight essential owner decisions together in one concise approval package.

Include recommended answers, visual comparisons where necessary and the consequences of each decision.

Do not repeatedly present the remaining nonessential owner questions before the beta.

9. Automatic checkpoint and recovery

Maintain a persistent development checkpoint containing:

* Current development objective.
* Active workers.
* Latest commit references.
* Completed tasks.
* Outstanding tasks.
* Pending builds and tests.
* Approval dependencies.
* Exact next actions.

Before any planned shutdown, preserve all work and push the appropriate development checkpoints.

Following an unexpected interruption, recover from the latest valid checkpoint without restarting completed development.

10. Deliver the next integrated build

Once essential corrections are ready:

* Integrate the validated changes.
* Run the full required CI matrix.
* Record every test result.
* Produce a downloadable macOS Apple Silicon DMG.
* Provide the exact commit and SHA-256 checksum.
* Include installation, migration, recovery and testing instructions.

An engineering test build may be produced before formal beta approval, provided it is clearly identified as such.

Do not merge into main, replace the previous Phase 1 beta or formally release Beta Test 1 without my approval.

11. Reporting

At every meaningful checkpoint, state:

* RUNNING, BLOCKED, PAUSED or COMPLETED.
* What is actively being worked on.
* The last successful checkpoint.
* The reason for any interruption.
* What happens next.
* Whether intervention from me is genuinely necessary.
* Estimated time to the next downloadable build.

Proceed immediately. Continue all authorised development until the integrated beta candidate is ready, a genuine external blocker prevents further work, or an existing resource limit is reached.