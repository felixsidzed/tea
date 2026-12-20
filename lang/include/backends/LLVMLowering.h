#pragma once

#include "mir/mir.h"
#include "backends/Lowering.h"

#include <llvm-c/Types.h>

namespace tea::backend {

	class LLVMLowering : public Lowering {
		LLVMModuleRef M = nullptr;
		LLVMContextRef C = nullptr;

		tea::map<tea::string, LLVMValueRef> globalMap;
		tea::umap<const mir::Value*, LLVMValueRef> valueMap;
		tea::umap<const mir::BasicBlock*, LLVMBasicBlockRef> blockMap;

	public:
		LLVMLowering(tea::Context& ctx);
		~LLVMLowering();

		tea::string name() override { return "llvm"; }
		tea::vector<tea::string> supportedTargets() override;

		void lower(const mir::Module* module, Options options) override;

	private:
		LLVMTypeRef lowerType(const Type* ty);
		void lowerGlobal(const mir::Global* g);
		LLVMValueRef lowerValue(const mir::Value* val);
		LLVMValueRef lowerFunction(const mir::Function* f);
		void lowerBlock(const mir::BasicBlock* block, LLVMBuilderRef builder);
	};

} // namespace tea::backend
