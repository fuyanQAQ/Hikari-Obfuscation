#ifndef _FUNCTION_CALL_OBFUSCATION_H_
#define _FUNCTION_CALL_OBFUSCATION_H_

#include "llvm/IR/PassManager.h"

namespace llvm {

class FunctionCallObfuscatePass : public PassInfoMixin<FunctionCallObfuscatePass> {
  bool Enabled;
public:
  explicit FunctionCallObfuscatePass(bool Enabled = true) : Enabled(Enabled) {}
  PreservedAnalyses run(Module &M, ModuleAnalysisManager &AM);
  static bool isRequired() { return true; }
};

} // namespace llvm

#endif
