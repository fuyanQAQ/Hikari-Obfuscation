// For open-source license, please refer to
// [License](https://github.com/HikariObfuscator/Hikari/wiki/License).
//===----------------------------------------------------------------------===//
#include "llvm/Transforms/Obfuscation/FunctionCallObfuscate.h"
#include "json.hpp"
#if LLVM_VERSION_MAJOR >= 17
#include "llvm/ADT/SmallString.h"
#include "llvm/TargetParser/Triple.h"
#else
#include "llvm/ADT/Triple.h"
#endif
#include "llvm/IR/Constants.h"
#include "llvm/IR/IRBuilder.h"
#include "llvm/IR/InstIterator.h"
#include "llvm/IR/Instructions.h"
#include "llvm/IR/Module.h"
#include "llvm/IR/Value.h"
#include "llvm/Support/CommandLine.h"
#include "llvm/Support/Path.h"
#include "llvm/Support/raw_ostream.h"
#include "llvm/Transforms/Obfuscation/Utils.h"
#include <fstream>
#include <set>

using namespace llvm;

static const int DARWIN_FLAG = 0x2 | 0x8;
static const int ANDROID64_FLAG = 0x00002 | 0x100;
static const int ANDROID32_FLAG = 0x0000 | 0x2;

static cl::opt<uint64_t>
    dlopen_flag("fco_flag",
                cl::desc("The value of RTLD_DEFAULT on your platform"),
                cl::value_desc("value"), cl::init(-1), cl::Optional);
static cl::opt<std::string>
    SymbolConfigPath("fcoconfig",
                     cl::desc("FunctionCallObfuscate Configuration Path"),
                     cl::value_desc("filename"), cl::init("+-x/"));
namespace llvm {
struct FunctionCallObfuscate {

  nlohmann::json Configuration;
  bool flag;
  bool initialized;
  Triple triple;
  FunctionCallObfuscate() {
    this->flag = true;
    this->initialized = false;
  }
  FunctionCallObfuscate(bool flag) {
    this->flag = flag;
    this->initialized = false;
  }
  StringRef getPassName() const { return "FunctionCallObfuscate"; }
  bool initialize(Module &M) {
    // Basic Defs
    std::string ConfigPath = SymbolConfigPath;
    if (ConfigPath == "+-x/") {
      SmallString<32> Path;
      if (sys::path::home_directory(Path)) { // Stolen from LineEditor.cpp
        sys::path::append(Path, "Hikari", "SymbolConfig.json");
        ConfigPath = Path.str().str();
      }
    }
    std::ifstream infile(ConfigPath);
    if (infile.good()) {
      errs() << "Loading Symbol Configuration From:" << ConfigPath
             << "\n";
      Configuration = nlohmann::json::parse(infile, nullptr, false);
      if (!Configuration.is_object()) {
        errs() << "[FunctionCallObfuscate] Invalid configuration; "
                  "expected an object mapping symbols to strings\n";
        Configuration = nlohmann::json::object();
      }
    } else {
      errs() << "Failed To Load Symbol Configuration From:" << ConfigPath
             << "\n";
    }
    this->triple = Triple(M.getTargetTriple());
    this->initialized = true;
    return true;
  }

  void HandleObjC(Function *F) {
    if (!triple.isOSDarwin())
      return;
    // Runtime registration is not a pure load. Retain functions whose
    // inferred contracts would be invalidated by adding a runtime call.
    if (F->getMemoryEffects() != MemoryEffects::unknown() ||
        F->hasFnAttribute(Attribute::NoSync) ||
        F->hasFnAttribute(Attribute::NoFree) ||
        F->hasFnAttribute(Attribute::NoCallback) ||
        F->hasFnAttribute(Attribute::WillReturn) ||
        F->hasFnAttribute(Attribute::Speculatable))
      return;
    for (BasicBlock &BB : *F)
      if (BB.isEHPad())
        return;
    Module *M = F->getParent();
    Type *PtrTy = PointerType::get(M->getContext(), 0);
    FunctionType *RegisterTy = FunctionType::get(PtrTy, {PtrTy}, false);
    if (GlobalValue *Existing = M->getNamedValue("sel_registerName")) {
      auto *Runtime = dyn_cast<Function>(Existing);
      if (!Runtime || !Runtime->isDeclaration() ||
          Runtime->getFunctionType() != RegisterTy ||
          Runtime->getCallingConv() != CallingConv::C)
        return;
    }
    SmallVector<LoadInst *, 16> Loads;
    for (Instruction &I : instructions(F))
      if (auto *Load = dyn_cast<LoadInst>(&I))
        Loads.push_back(Load);
    for (LoadInst *Load : Loads) {
      if (!Load->isSimple() || Load->getType() != PtrTy)
        continue;
      auto *Ref = dyn_cast<GlobalVariable>(Load->getPointerOperand());
      if (!Ref || !Ref->hasInitializer() || Ref->isThreadLocal() ||
          Ref->isExternallyInitialized() || !Ref->hasLocalLinkage() ||
          Ref->getAddressSpace() != 0 ||
          Ref->getValueType() != PtrTy ||
          !Ref->getName().starts_with("OBJC_SELECTOR_REFERENCES") ||
          !Ref->getSection().contains(",__objc_selrefs"))
        continue;
      // Retain class references and all metadata roots. Class symbol names
      // alone do not establish their runtime names or weak-import semantics.
      bool OnlyLoads = true;
      for (User *U : Ref->users()) {
        if (auto *OtherLoad = dyn_cast<LoadInst>(U)) {
          OnlyLoads &= OtherLoad->isSimple() &&
                       OtherLoad->getPointerOperand() == Ref &&
                       OtherLoad->getType() == PtrTy;
          continue;
        }
        // The standard metadata retention arrays are not address escapes.
        auto *Array = dyn_cast<ConstantArray>(U);
        if (!Array || Array->use_empty()) {
          OnlyLoads = false;
          break;
        }
        for (User *Root : Array->users()) {
          auto *GV = dyn_cast<GlobalVariable>(Root);
          OnlyLoads &= GV && (GV->getName() == "llvm.compiler.used" ||
                              GV->getName() == "llvm.used");
        }
      }
      if (!OnlyLoads)
        continue;
      auto *Name = dyn_cast<GlobalVariable>(
          Ref->getInitializer()->stripPointerCasts());
      if (!Name || !Name->hasInitializer() || !Name->isConstant() ||
          !Name->hasLocalLinkage() || Name->isThreadLocal() ||
          Name->isExternallyInitialized() || Name->getAddressSpace() != 0)
        continue;
      auto *Bytes = dyn_cast<ConstantDataArray>(Name->getInitializer());
      if (!Bytes || !Bytes->isCString() || Bytes->getAsCString().empty())
        continue;
      IRBuilder<> Builder(Load);
      Value *Text = Builder.CreateGlobalString(Bytes->getAsCString());
      auto *Call = Builder.CreateCall(
          M->getOrInsertFunction("sel_registerName", RegisterTy), {Text});
      Call->setDebugLoc(Load->getDebugLoc());
      Load->replaceAllUsesWith(Call);
      Load->eraseFromParent();
    }
  }
  bool transformFunction(Function &F) {
    // Construct Function Prototypes
    if (!toObfuscate(flag, &F, "fco"))
      return false;
    errs() << "Running FunctionCallObfuscate On " << F.getName() << "\n";
    Module *M = F.getParent();
    if (!this->initialized)
      initialize(*M);
    if (!triple.isAndroid() && !triple.isOSDarwin()) {
      errs() << "Unsupported Target Triple: " << M->getTargetTriple().str() << "\n";
      return false;
    }
    HandleObjC(&F);
    Type *Int32Ty = Type::getInt32Ty(M->getContext());
    Type *Int8PtrTy = Type::getInt8Ty(M->getContext())->getPointerTo();
    // ObjC Runtime Declarations
    FunctionType *dlopen_type = FunctionType::get(
        Int8PtrTy, {Int8PtrTy, Int32Ty},
        false); // int has a length of 32 on both 32/64bit platform
    FunctionType *dlsym_type =
        FunctionType::get(Int8PtrTy, {Int8PtrTy, Int8PtrTy}, false);
    FunctionCallee dlopen_decl =
        M->getOrInsertFunction("dlopen", dlopen_type);
    FunctionCallee dlsym_decl =
        M->getOrInsertFunction("dlsym", dlsym_type);
    // Begin Iteration
    for (BasicBlock &BB : F) {
      for (Instruction &Inst : BB) {
        if (isa<CallInst>(&Inst) || isa<InvokeInst>(&Inst)) {
          auto &CS = cast<CallBase>(Inst);
          Function *calledFunction = CS.getCalledFunction();
          // Simple Extracting Failed
          // Use our own implementation
          if (!calledFunction)
            continue;
          StringRef Name = calledFunction->getName();
          if (Name.starts_with("\1"))
            Name = Name.drop_front();
          if (Name.starts_with("objc_") || Name.starts_with("swift_") ||
              Name.starts_with("clang.") || Name.starts_with("-[") ||
              Name.starts_with("+["))
            continue;
          if (CS.getCallingConv() != CallingConv::C ||
              calledFunction->getCallingConv() != CallingConv::C ||
              CS.getFunctionType() != calledFunction->getFunctionType() ||
              CS.getFunctionType()->isVarArg() || CS.hasOperandBundles() ||
              CS.isConvergent() || CS.hasFnAttr(Attribute::ReturnsTwice) ||
              CS.hasFnAttr(Attribute::NoDuplicate) ||
              calledFunction->hasFnAttribute(Attribute::Convergent) ||
              calledFunction->hasFnAttribute(Attribute::ReturnsTwice) ||
              calledFunction->hasFnAttribute(Attribute::NoDuplicate) ||
              calledFunction->hasExternalWeakLinkage() ||
              (isa<CallInst>(CS) && cast<CallInst>(CS).isTailCall()))
            continue;
          bool SpecialABI = false;
          for (unsigned I = 0; I < CS.arg_size(); ++I)
            for (Attribute::AttrKind Kind :
                 {Attribute::StructRet, Attribute::ByVal, Attribute::InAlloca,
                  Attribute::Preallocated, Attribute::SwiftSelf,
                  Attribute::SwiftError, Attribute::SwiftAsync, Attribute::Nest})
              SpecialABI |= CS.paramHasAttr(I, Kind) ||
                            calledFunction->getAttributes().hasParamAttr(I, Kind);
          if (SpecialABI)
            continue;
#if LLVM_VERSION_MAJOR >= 18
          if (calledFunction->getName().starts_with("hikari_"))
#else
          if (calledFunction->getName().startswith("hikari_"))
#endif
            continue;

          // It's only safe to restrict our modification to external symbols
          // Otherwise stripped binary will crash
          if (!calledFunction->empty() ||
              calledFunction->getName() == "dlsym" ||
              calledFunction->getName() == "dlopen" ||
              calledFunction->isIntrinsic())
            continue;

          if (this->Configuration.find(calledFunction->getName().str()) !=
              this->Configuration.end()) {
            const auto &Entry = Configuration[calledFunction->getName().str()];
            if (!Entry.is_string())
              continue;
            std::string sname = Entry.get<std::string>();
            if (sname.empty() || sname.find('\0') != std::string::npos)
              continue;
            StringRef calledFunctionName = StringRef(sname);
            uint64_t Flags = dlopen_flag;
            if (triple.isOSDarwin()) {
              if (Flags == uint64_t(-1))
                Flags = DARWIN_FLAG;
            } else if (triple.isAndroid()) {
              if (Flags == uint64_t(-1))
                Flags = triple.isArch64Bit() ? ANDROID64_FLAG : ANDROID32_FLAG;
            }
            IRBuilder<> IRB(&CS);
            Value *Handle = IRB.CreateCall(
                dlopen_decl, {Constant::getNullValue(Int8PtrTy),
                              ConstantInt::get(Int32Ty, Flags)});
            // Create dlsym call
            Value *fp = IRB.CreateCall(
                dlsym_decl,
                {Handle, IRB.CreateGlobalStringPtr(calledFunctionName)});
            Value *Resolved =
                IRB.CreateBitCast(fp, CS.getCalledOperand()->getType());
            // Keep the original import as a fallback for unavailable symbols.
            Value *Available = IRB.CreateAnd(IRB.CreateIsNotNull(Handle),
                                            IRB.CreateIsNotNull(fp));
            CS.setCalledOperand(IRB.CreateSelect(
                Available, Resolved, CS.getCalledOperand(), "fco.target"));
          }
        }
      }
    }
    return true;
  }
};

} // namespace llvm


PreservedAnalyses llvm::FunctionCallObfuscatePass::run(Module &M, ModuleAnalysisManager &) {

  FunctionCallObfuscate Transform(Enabled);
  SmallVector<Function *, 32> Functions;
  for (Function &F : M)
    if (!F.isDeclaration() && !hasObfuscationSwiftError(F))
      Functions.push_back(&F);
  for (Function *F : Functions)
    Transform.transformFunction(*F);

  // These transforms may edit globals as well as instructions. Do not retain
  // cached module or function analyses across the transformation.
  return PreservedAnalyses::none();
}
