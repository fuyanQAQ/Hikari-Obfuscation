#ifndef _STRING_ENCRYPTION_H_
#define _STRING_ENCRYPTION_H_

#include "llvm/IR/PassManager.h"

namespace llvm {

class StringEncryptionPass : public PassInfoMixin<StringEncryptionPass> {
  bool Enabled;
public:
  explicit StringEncryptionPass(bool Enabled = true) : Enabled(Enabled) {}
  PreservedAnalyses run(Module &M, ModuleAnalysisManager &AM);
  static bool isRequired() { return true; }
};

} // namespace llvm

#endif
