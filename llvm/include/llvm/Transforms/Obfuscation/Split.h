#ifndef _SPLIT_H_
#define _SPLIT_H_

#include "llvm/IR/PassManager.h"

namespace llvm {

class SplitBasicBlocksPass : public PassInfoMixin<SplitBasicBlocksPass> {
  bool Enabled;

public:
  explicit SplitBasicBlocksPass(bool Enabled = true) : Enabled(Enabled) {}
  PreservedAnalyses run(Function &F, FunctionAnalysisManager &AM);
  static bool isRequired() { return true; }
};

} // namespace llvm

#endif
