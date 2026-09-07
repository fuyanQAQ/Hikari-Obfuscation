#ifndef _INDIRECT_BRANCH_H_
#define _INDIRECT_BRANCH_H_

#include "llvm/IR/PassManager.h"

namespace llvm {

class IndirectBranchPass : public PassInfoMixin<IndirectBranchPass> {
  bool Enabled;
public:
  explicit IndirectBranchPass(bool Enabled = true) : Enabled(Enabled) {}
  PreservedAnalyses run(Module &M, ModuleAnalysisManager &AM);
  static bool isRequired() { return true; }
};

} // namespace llvm

#endif
