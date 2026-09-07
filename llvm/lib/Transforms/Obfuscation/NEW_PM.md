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

After installing into an already patched Hanabi toolchain, run
`tests/run-npm-smoke.py LIB_DIR HANABI_TOOLCHAIN_DIR --installed`.
This mode does not set DYLD_INSERT_LIBRARIES; compilation and linking use
the installed compiler and its embedded loader dependency directly.
Each subprocess has a timeout. These are macOS smoke tests, not iOS injection,
memory-pressure, or exhaustive semantic validation.

## First algorithm-adaptation batch

Split now rejects EH-pad blocks and chooses entry-block split points after the
last static alloca, not just after an initial contiguous run of allocas.
Substitution uses a per-round candidate snapshot, removes replaced dead
operators, and honors zero probability exactly. It currently restricts
replacement to scalar integer operators: vector handling in the shared
substitution helpers still needs a separate audit.

`tests/check-low-risk.py` checks probability boundaries, vector preservation,
and static-alloca placement over ten seeds. The main smoke harness also includes
C++ exception, virtual-call, and template coverage. These changes are not a full
audit of arithmetic identities, undef/poison semantics, growth limits, or the
remaining algorithms.

## ConstantEncryption boundary checks

Global-initializer encryption now requires exclusively direct, same-width,
non-atomic, non-volatile loads/stores. Address escapes and aliases, partial
accesses, TLS, externally initialized globals, and explicitly sectioned globals
retain their original storage representation. The implementation previously
changed the initializer even when it could not rewrite every user.

Both optional probability controls now use a strict comparison so zero means
zero. Zero rounds no longer lower constant expressions. Operand-bundle
exclusion in constant encryption uses CallBase, covering invoke as well as call.
The low-risk IR test verifies these boundaries. This is not yet an exhaustive
audit of global memory semantics or code growth.

## StringEncryption publication

Each shared decryption destination now has an atomic 0/1/2 state
(unclaimed/decrypting/ready). A compare-exchange elects one writer, which
publishes completion with release ordering; other callers wait with acquire
loads. The existing per-function flag is only a fast path after every referenced
buffer is ready. A per-function load/store alone did not exclude concurrent
writers from different functions sharing the same destination.

`tests/check-string-race.py` runs an eight-thread first-use fixture, with two
callers referring to the same string, twenty fresh executions per configuration.
It covers baseline, strcry, and allobf at O0/O2 with timeouts. This does not
establish async-signal safety: re-entering a pending initialization from a signal
handler on its owning thread is unsupported. ThreadSanitizer and iOS injection
testing are still separate work.

## FunctionWrapper ABI boundary

FunctionWrapper now uses CallBase directly instead of allocating legacy
CallSite adapters. It forwards the original call type, calling convention,
parameter attributes, and result attributes at both new boundaries. Wrapper
definitions do not inherit arbitrary call-site function attributes. Noreturn
calls end in unreachable; an outer invoke retains its unwind destination.

The current accepted subset is direct, exact-type, non-variadic C-convention
calls. Swift and other calling conventions, intrinsic/runtime Objective-C
calls, tail calls, operand bundles, byval/sret/inalloca/preallocated and special
Swift/nest parameters, returns-twice, and non-duplicable calls are excluded.
This deliberately reduces coverage until those ABI contracts are separately
tested. It is not a claim of complete ARC compatibility for every C function.
Zero wrapper probability and zero layers are respected.

`tests/check-wrapper.py` checks signext forwarding across two wrapper layers
and representative excluded call shapes in emitted IR. The full smoke harness
remains the runtime regression check.

## FunctionCallObfuscate lookup boundary

Configuration parsing now disables JSON exceptions and requires an object.
Non-string, empty, and embedded-NUL mappings are ignored. Default-path
resolution and target-specific loader flags no longer mutate command-line
options shared across modules; an explicit fco_flag is respected.

Dynamic lookup uses CallBase and FunctionCallee, occurs immediately before the
original call, and selects the original imported function when the handle or
symbol lookup fails. This intentionally retains the original import, trading
symbol hiding for a fallback. Configured replacements must still have the same
ABI and semantics as the original function; a non-null address cannot establish
that contract.

Only exact direct, non-variadic C calls are eligible. Tail calls, operand
bundles, weak imports, special parameter ABIs, Swift/Objective-C runtime entry
points, convergent, returns-twice, and non-duplicable calls are excluded.
The original call/invoke and its attributes are retained.

`tests/check-fco.py` covers valid and missing symbols, malformed/wrong-shaped
configuration at O0/O2, placement after preceding side effects, and representative
ABI exclusions. Loader lifetime, reentrancy, and inferred function attributes
in dynamic symbol lookup still require further auditing. These tests do not
establish iOS injected-dylib correctness.

## FunctionCallObfuscate Objective-C references

Selector rewriting now snapshots ordinary pointer loads in the selected
function, rather than traversing and replacing every instruction using a shared
global across the module. Functions excluded with nofco remain unchanged.
Only local selector-reference globals in the selector-reference section,
with validated constant C-string initializers and load/retention-array uses,
are eligible. Atomic/volatile access, address escape, nonzero offsets,
malformed initializers, and incompatible runtime declarations retain the
original load. Functions with restricted memory/synchronization/callback
contracts or EH-pad blocks are conservatively excluded from selector rewriting.

The original class-reference loads, selector globals, name globals, llvm.used,
and llvm.compiler.used roots are retained. There is no longer a cleanup that
rebuilds a shortened retention array using its previous array type.
Class references are no longer converted to objc_getClass from symbol spelling:
this deliberately reduces obfuscation coverage until runtime-name, weak-import,
and class-binding semantics have dedicated support. Selector registration
continues for the validated subset; this is not a full disable of FCO.

tests/check-fco-objc.py checks selected versus excluded shared users, metadata
root counts, malformed shapes, unusual accesses, and runtime declaration
conflicts. Its native Objective-C fixture uses a distinct runtime class name
and compares selector identity and method availability, with five fresh
executions each of baseline/FCO/allobf at O0/O2. These are macOS tests, not
iOS device injection tests, and do not establish signal-handler reentrancy.
