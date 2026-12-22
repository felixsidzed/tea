#include "codegen.h"

namespace tea {

	void CodeGen::emitVariable(const AST::VariableNode* node) {
		mir::Value* allocated = builder.alloca_(node->type, node->name + ".addr");
		mir::Value* init = nullptr;
		if (node->initializer) {
			init = emitExpression(node->initializer.get());
			builder.store(allocated, init, node->hasattr(mir::VariableAttribute::Volatile));
		}

		tea::umap<mir::VariableAttribute, mir::ValueList> attrParams;
		for (const auto& [e, el] : node->attrParams) {
			mir::ValueList vl;
			for (const auto& expr : el)
				vl.push(emitExpression(expr.get(), EmissionFlags::Constant));
			attrParams[e] = vl;
		}

		locals[node->name] = {
			.loaded = nullptr,
			.allocated = allocated,
			.initializer = init,
			.attrs = node->attrs,
			.attrParams = attrParams
		};

	}

} // namespace tea
