#ifndef _ANTI_HOOK_H_
#define _ANTI_HOOK_H_

#include "llvm/IR/PassManager.h"

namespace llvm {

class AntiHookPass : public PassInfoMixin<AntiHookPass> {
  bool Enabled;
public:
  explicit AntiHookPass(bool Enabled = true) : Enabled(Enabled) {}
  PreservedAnalyses run(Module &M, ModuleAnalysisManager &AM);
  static bool isRequired() { return true; }
};

} // namespace llvm

#endif
