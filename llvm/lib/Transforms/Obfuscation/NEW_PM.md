# New Pass Manager integration

All twelve transformation entry points use `PassInfoMixin` and return
`PreservedAnalyses`. Utils is a helper library, not a scheduled pass. There are
no legacy pass factories, `INITIALIZE_PASS` registrations, or legacy schedulers.

`addObfuscationPipeline(ModulePassManager &)` is the Hanabi entry point.
It appends preparation, individual transformation stages, and cleanup directly
to the caller's module pipeline. It does not recursively run a module pipeline
against the caller's active analysis manager.

## Scope and state

SplitBasicBlocks and Substitution are function passes. Their local New PM
function pipeline has its own registered analysis manager, because the injected
host LLVM and the dependency dylib must not exchange analysis-key identities.
The enclosing module stage conservatively invalidates analyses.

The other passes have module scope, including BogusControlFlow, Flattening, and
FunctionCallObfuscate. Some of their helpers operate on functions, but may add
functions, strings, globals, or shared jump tables. Their module entry points
construct fresh transformation state and conservatively invalidate analyses.
There is no claim that their old bool return values accurately describe every
IR mutation.

Scheduling is now stage-major: Split visits the eligible functions, then BCF,
then Flattening, then Substitution. It no longer interleaves these four stages
one function at a time. This can change PRNG consumption and generated output.
Function snapshots in BCF, Flattening, and FCO prevent these stages from
revisiting functions they create in the same traversal.

The existing command-line and annotation names are retained. The migration
does not expand `enable-allobf`: AntiDebugging, AntiHooking, and
ConstantEncryption still require their separate flags, as in the input tree.

## Compatibility checks

The common eligibility check rejects declarations, available-externally
definitions, presplit coroutines, swifterror storage/parameters, and functions
containing musttail calls. These checks are based on IR structure rather than
Swift symbol prefixes. They are conservative restrictions, not full support
for transforming those constructs.

Flattening now demotes PHIs before destroying predecessor edges and initializes
the dispatcher from the actual entry successor rather than block-list order.

The pre-existing AntiClassDump method-list-preservation workaround is unchanged.
This migration does not establish that its complete anti-class-dump behavior
works. AntiDebugging and AntiHooking may intentionally affect runtime behavior.

## Regression harness

Run `tests/run-npm-smoke.py BUILD_LIB_DIR XCODE_TOOLCHAIN_DIR` using an unmodified
Xcode toolchain. The script injects only the newly built loader during
compilation. It compiles C, Objective-C, and Swift at two optimization levels,
using each individual flag and allobf, plus an uninjected baseline.

For all cases except AntiDebugging and AntiHooking, it links and runs the output
without injecting the loader and compares stdout with the baseline. Swift
covers throws, generics, and async entry; Objective-C covers initialization and
selector lookup. Logs and binaries are retained in a unique temporary directory.
Each subprocess has a timeout. These are macOS smoke tests, not iOS injection,
memory-pressure, or exhaustive semantic validation.
