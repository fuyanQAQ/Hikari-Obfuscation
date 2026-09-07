#ifndef _FUNCTION_WRAPPER_H_
#define _FUNCTION_WRAPPER_H_

#include "llvm/IR/PassManager.h"

namespace llvm {

class FunctionWrapperPass : public PassInfoMixin<FunctionWrapperPass> {
  bool Enabled;
public:
  explicit FunctionWrapperPass(bool Enabled = true) : Enabled(Enabled) {}
  PreservedAnalyses run(Module &M, ModuleAnalysisManager &AM);
  static bool isRequired() { return true; }
};

} // namespace llvm

#endif
