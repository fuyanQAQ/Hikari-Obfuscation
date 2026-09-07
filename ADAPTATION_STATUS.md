# New PM adaptation checkpoint

This branch preserves the current Obfuscation adaptation work, not a validated
production release. Headers and implementation retain the parent newpm branch's
llvm/include and llvm/lib layout.

## Current state

- New PM migration and partial algorithm compatibility work are included.
- IndirectBranch and FunctionWrapper batch compiler-used registration without
  reducing wrapper layers or dropping jump tables.
- AntiClassDump schedules each class once after collecting class dependencies.
- StringEncryption retains inline per-buffer concurrent initialization.
  The experimental outlined initializer implementation has been withdrawn.
- Existing AntiClassDump method-list preservation remains a compatibility
  workaround, not complete anti-class-dump protection.

## Known limits

Meet compilation regressed after algorithm adaptation. A guarded single-file
comparison confirmed that the pre-adaptation backup completed ValidationManager
while the installed adaptation version exceeded the 2 GiB test budget.
Subsequent internal-allocation fixes improved some cases, but SCLAlertView
still reached a memory or time limit during investigation. This is unresolved.

Earlier four-language smoke results do not certify the final checkpoint:
the final edits have not completed a full regression run. Some focused tests
passed before subsequent edits; newly extended tests also require rerunning.
No claim of complete optimization-level, mixed-language, or iOS injected-dylib
compatibility is made.

The installed Hanabi toolchain was restored to the pre-adaptation library
backup. This branch does not contain that binary or modify Hanabi itself.
