// For open-source license, please refer to
// [License](https://github.com/HikariObfuscator/Hikari/wiki/License).
//===----------------------------------------------------------------------===//
/*
  Hikari 's own "Pass Scheduler".
  Because currently there is no way to add dependency to transform passes
  Ref : http://lists.llvm.org/pipermail/llvm-dev/2011-February/038109.html
*/
#include "llvm/Transforms/Obfuscation/Obfuscation.h"
#include "llvm/IR/Instructions.h"
#include "llvm/Passes/PassBuilder.h"
#include "llvm/Support/CommandLine.h"
#include "llvm/Transforms/Obfuscation/Utils.h"

using namespace llvm;

// Begin Obfuscator Options
static cl::opt<uint64_t> AesSeed("aesSeed", cl::init(0x1337),
                                 cl::desc("seed for the PRNG"));
static cl::opt<bool> EnableAntiClassDump("enable-acdobf", cl::init(false),
                                         cl::NotHidden,
                                         cl::desc("Enable AntiClassDump."));
static cl::opt<bool> EnableAntiHooking("enable-antihook", cl::init(false),
                                       cl::NotHidden,
                                       cl::desc("Enable AntiHooking."));
static cl::opt<bool> EnableAntiDebugging("enable-adb", cl::init(false),
                                         cl::NotHidden,
                                         cl::desc("Enable AntiDebugging."));
static cl::opt<bool>
    EnableBogusControlFlow("enable-bcfobf", cl::init(false), cl::NotHidden,
                           cl::desc("Enable BogusControlFlow."));
static cl::opt<bool> EnableFlattening("enable-cffobf", cl::init(false),
                                      cl::NotHidden,
                                      cl::desc("Enable Flattening."));
static cl::opt<bool>
    EnableBasicBlockSplit("enable-splitobf", cl::init(false), cl::NotHidden,
                          cl::desc("Enable BasicBlockSpliting."));
static cl::opt<bool>
    EnableSubstitution("enable-subobf", cl::init(false), cl::NotHidden,
                       cl::desc("Enable Instruction Substitution."));
static cl::opt<bool> EnableAllObfuscation("enable-allobf", cl::init(false),
                                          cl::NotHidden,
                                          cl::desc("Enable All Obfuscation."));
static cl::opt<bool> EnableFunctionCallObfuscate(
    "enable-fco", cl::init(false), cl::NotHidden,
    cl::desc("Enable Function CallSite Obfuscation."));
static cl::opt<bool>
    EnableStringEncryption("enable-strcry", cl::init(false), cl::NotHidden,
                           cl::desc("Enable String Encryption."));
static cl::opt<bool>
    EnableConstantEncryption("enable-constenc", cl::init(false), cl::NotHidden,
                             cl::desc("Enable Constant Encryption."));
static cl::opt<bool>
    EnableIndirectBranching("enable-indibran", cl::init(false), cl::NotHidden,
                            cl::desc("Enable Indirect Branching."));
static cl::opt<bool>
    EnableFunctionWrapper("enable-funcwra", cl::init(false), cl::NotHidden,
                          cl::desc("Enable Function Wrapper."));
// End Obfuscator Options

namespace {
class PrepareObfuscationPass : public PassInfoMixin<PrepareObfuscationPass> {
public:
  PreservedAnalyses run(Module &M, ModuleAnalysisManager &) {
    if (AesSeed != 0x1337)
      cryptoutils->prng_seed(AesSeed);
    else
      cryptoutils->prng_seed();
    errs() << "Running Hikari On " << M.getSourceFileName() << "\n";
    annotation2Metadata(M);
    return PreservedAnalyses::none();
  }
  static bool isRequired() { return true; }
};

// Use an isolated function manager: injected Apple LLVM and Deps must not
// exchange AnalysisKey addresses. Module invalidation covers the local work.
template <typename PassT>
class LocalFunctionPipelinePass
    : public PassInfoMixin<LocalFunctionPipelinePass<PassT>> {
  bool Enabled;
public:
  explicit LocalFunctionPipelinePass(bool Enabled) : Enabled(Enabled) {}
  PreservedAnalyses run(Module &M, ModuleAnalysisManager &) {
    PassBuilder PB;
    FunctionAnalysisManager FAM;
    PB.registerFunctionAnalyses(FAM);
    FunctionPassManager FPM;
    FPM.addPass(PassT(Enabled));
    for (Function &F : M)
      if (!F.isDeclaration() && !hasObfuscationSwiftError(F))
        FPM.run(F, FAM);
    return PreservedAnalyses::none();
  }
  static bool isRequired() { return true; }
};

class CleanupObfuscationPass : public PassInfoMixin<CleanupObfuscationPass> {
public:
  PreservedAnalyses run(Module &M, ModuleAnalysisManager &) {
    SmallVector<Function *, 8> ToDelete;
    for (Function &F : M) {
      if (!F.isDeclaration() || !F.getName().starts_with("hikari_"))
        continue;
      SmallVector<Instruction *, 8> Calls;
      for (User *U : F.users())
        if (auto *Call = dyn_cast<CallInst>(U))
          if (Call->use_empty())
            Calls.push_back(Call);
      for (Instruction *I : Calls)
        I->eraseFromParent();
      if (F.use_empty())
        ToDelete.push_back(&F);
    }
    for (Function *F : ToDelete)
      F->eraseFromParent();
    errs() << "Hikari Out\n";
    return PreservedAnalyses::none();
  }
  static bool isRequired() { return true; }
};
} // namespace

void llvm::addObfuscationPipeline(ModulePassManager &MPM) {
  MPM.addPass(PrepareObfuscationPass());
  MPM.addPass(AntiHookPass(EnableAntiHooking));
  MPM.addPass(AntiClassDumpPass(EnableAllObfuscation || EnableAntiClassDump));
  MPM.addPass(FunctionCallObfuscatePass(
      EnableAllObfuscation || EnableFunctionCallObfuscate));
  MPM.addPass(AntiDebuggingPass(EnableAntiDebugging));
  MPM.addPass(StringEncryptionPass(EnableAllObfuscation || EnableStringEncryption));
  MPM.addPass(LocalFunctionPipelinePass<SplitBasicBlocksPass>(
      EnableAllObfuscation || EnableBasicBlockSplit));
  MPM.addPass(BogusControlFlowPass(EnableAllObfuscation || EnableBogusControlFlow));
  MPM.addPass(FlatteningPass(EnableAllObfuscation || EnableFlattening));
  MPM.addPass(LocalFunctionPipelinePass<SubstitutionPass>(
      EnableAllObfuscation || EnableSubstitution));
  MPM.addPass(ConstantEncryptionPass(EnableConstantEncryption));
  MPM.addPass(IndirectBranchPass(EnableAllObfuscation || EnableIndirectBranching));
  MPM.addPass(FunctionWrapperPass(EnableAllObfuscation || EnableFunctionWrapper));
  MPM.addPass(CleanupObfuscationPass());
}
