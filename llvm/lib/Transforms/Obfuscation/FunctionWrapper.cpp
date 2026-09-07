// For open-source license, please refer to
// [License](https://github.com/HikariObfuscator/Hikari/wiki/License).
#include "llvm/Transforms/Obfuscation/FunctionWrapper.h"
#include "llvm/IR/IRBuilder.h"
#include "llvm/IR/InstIterator.h"
#include "llvm/IR/Instructions.h"
#include "llvm/IR/Module.h"
#include "llvm/Support/CommandLine.h"
#include "llvm/Transforms/Obfuscation/CryptoUtils.h"
#include "llvm/Transforms/Obfuscation/Utils.h"
#include "llvm/Transforms/Utils/ModuleUtils.h"

using namespace llvm;

static cl::opt<uint32_t> ProbRate(
    "fw_prob", cl::desc("FunctionWrapper call-site probability [0,100]"),
    cl::init(30));
static cl::opt<uint32_t> ObfTimes(
    "fw_times", cl::desc("Number of wrapper layers per call site"), cl::init(2));

namespace {
bool canWrap(const CallBase &Call) {
  const auto *Callee =
      dyn_cast<Function>(Call.getCalledOperand()->stripPointerCasts());
  if (!Callee || Callee->isIntrinsic() || Call.hasOperandBundles() ||
      Call.getCallingConv() != CallingConv::C ||
      Callee->getCallingConv() != CallingConv::C ||
      Call.getFunctionType() != Callee->getFunctionType() ||
      Call.getFunctionType()->isVarArg() || Call.isConvergent() ||
      Call.hasFnAttr(Attribute::ReturnsTwice) ||
      Call.hasFnAttr(Attribute::NoDuplicate) ||
      Callee->hasFnAttribute(Attribute::ReturnsTwice) ||
      Callee->hasFnAttribute(Attribute::NoDuplicate))
    return false;
  if (const auto *CI = dyn_cast<CallInst>(&Call))
    if (CI->isTailCall())
      return false;

  StringRef Name = Callee->getName();
  if (Name.starts_with("\1"))
    Name = Name.drop_front();
  // ARC autorelease handshakes and Objective-C dispatch are not ordinary
  // transparent C calls even when their LLVM calling convention is C.
  if (Name.starts_with("objc_") || Name.starts_with("clang.") ||
      Name.starts_with("swift_") || Name.starts_with("-[") ||
      Name.starts_with("+["))
    return false;

  for (unsigned I = 0; I < Call.arg_size(); ++I)
    for (Attribute::AttrKind Kind :
         {Attribute::StructRet, Attribute::ByVal, Attribute::InAlloca,
          Attribute::Preallocated, Attribute::SwiftSelf, Attribute::SwiftError,
          Attribute::SwiftAsync, Attribute::Nest}) {
      if (Call.paramHasAttr(I, Kind) ||
          Callee->getAttributes().hasParamAttr(I, Kind))
        return false;
    }
  return true;
}

Function *createWrapper(CallBase &Call) {
  Module &M = *Call.getModule();
  FunctionType *Type = Call.getFunctionType();
  auto *Wrapper = Function::Create(Type, GlobalValue::InternalLinkage,
                                   "HikariFunctionWrapper", M);
  Wrapper->setCallingConv(Call.getCallingConv());
  SmallVector<AttributeSet, 8> ParamAttrs;
  for (unsigned I = 0; I < Call.arg_size(); ++I)
    ParamAttrs.push_back(Call.getAttributes().getParamAttrs(I));
  // Preserve parameter/result ABI without copying arbitrary call-site
  // function attributes onto a definition.
  Wrapper->setAttributes(AttributeList::get(
      M.getContext(), AttributeSet(), Call.getAttributes().getRetAttrs(),
      ParamAttrs));
  BasicBlock *Entry = BasicBlock::Create(M.getContext(), "entry", Wrapper);
  IRBuilder<> Builder(Entry);
  SmallVector<Value *, 8> Args;
  for (Argument &Arg : Wrapper->args())
    Args.push_back(&Arg);
  CallInst *Inner = Builder.CreateCall(Type, Call.getCalledOperand(), Args);
  Inner->setCallingConv(Call.getCallingConv());
  Inner->setAttributes(Call.getAttributes());
  if (Call.doesNotReturn())
    Builder.CreateUnreachable();
  else if (Type->getReturnType()->isVoidTy())
    Builder.CreateRetVoid();
  else
    Builder.CreateRet(Inner);
  Call.setCalledFunction(Wrapper);
  return Wrapper;
}
} // namespace

PreservedAnalyses FunctionWrapperPass::run(Module &M, ModuleAnalysisManager &) {
  if (ObfTimes == 0)
    return PreservedAnalyses::all();
  SmallVector<CallBase *, 32> Calls;
  for (Function &F : M) {
    if (!toObfuscate(Enabled, &F, "fw"))
      continue;
    uint32_t Probability = ProbRate;
    toObfuscateUint32Option(&F, "fw_prob", &Probability);
    if (Probability > 100) {
      errs() << "-fw_prob must be between 0 and 100\n";
      continue;
    }
    errs() << "Running FunctionWrapper On " << F.getName() << "\n";
    for (Instruction &I : instructions(F))
      if (auto *Call = dyn_cast<CallBase>(&I))
        if ((isa<CallInst>(Call) || isa<InvokeInst>(Call)) &&
            canWrap(*Call) && cryptoutils->get_range(100) < Probability)
          Calls.push_back(Call);
  }
  SmallVector<GlobalValue *, 32> Wrappers;
  for (CallBase *Call : Calls)
    for (uint32_t I = 0; I < ObfTimes; ++I)
      Wrappers.push_back(createWrapper(*Call));
  // Keep every wrapper, without rebuilding the full retention array per layer.
  if (!Wrappers.empty())
    appendToCompilerUsed(M, Wrappers);
  // Annotation processing may mutate IR even if no call was selected.
  return PreservedAnalyses::none();
}
