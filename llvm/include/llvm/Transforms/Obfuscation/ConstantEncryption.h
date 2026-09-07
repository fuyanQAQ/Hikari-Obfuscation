#ifndef _CONSTANT_ENCRYPTION_H_
#define _CONSTANT_ENCRYPTION_H_

#include "llvm/IR/PassManager.h"

namespace llvm {

class ConstantEncryptionPass : public PassInfoMixin<ConstantEncryptionPass> {
  bool Enabled;

public:
  explicit ConstantEncryptionPass(bool Enabled = true) : Enabled(Enabled) {}
  PreservedAnalyses run(Module &M, ModuleAnalysisManager &AM);
  static bool isRequired() { return true; }
};

} // namespace llvm

#endif
