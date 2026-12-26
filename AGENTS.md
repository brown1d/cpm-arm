# CP/M-ARM local development

Read docs/handoff.md, docs/plan.md and docs/progress.md before changing code. Check git status and recent commits. Preserve local changes. The user prefers local Git on the Mac in /Users/dbrown/cpm-arm. Keep work local and do not publish or push unless requested. Do not send messages or email for this project.

Use the numbered plan as the roadmap. Work in independently reviewable phases. Keep the C interface to CP/M isolated from Circle C++ types. Retain the Pi 3 AArch32 target and the QEMU regression tests. No Linux on the target. Update docs/progress.md with files changed, commands, actual results and hardware checks still pending. Keep commits scoped to each completed phase. Inspect README.md before building. The historical 0.2 prebuilt folder is a reference snapshot.

At each handoff, update docs/handoff.md with the next task and any changes to the design. Treat older milestone descriptions as history if later commits supersede them.
