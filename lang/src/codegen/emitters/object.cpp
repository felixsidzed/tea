#include "codegen.h"

#include "mir/mir.h"
#include "core/tea.h"

namespace tea {

	void CodeGen::emitObject(const AST::ClassNode* node) {
		structMap[node->type] = node;
		
		for (const auto& member : node->members) {
			if (member->kind != AST::NodeKind::Function && member->kind != AST::NodeKind::FunctionImport)
				continue;

			tea::vector<Type*> argTypes;
			if (auto* fn = AST::nodecast<AST::FunctionNode>(member))
				for (const auto& arg : fn->params)
					argTypes.emplace(arg.first);
			else if (auto* fin = AST::nodecast<AST::FunctionImportNode>(member))
				for (const auto& arg : fin->params)
					argTypes.emplace(arg.first);

			if (auto* method = AST::nodecast<AST::FunctionNode>(member)) {
				mir::Function* f = module->addFunction(std::format("{}_{}", node->type->name, method->name).c_str(), ctx.types.Function(method->returnType, argTypes, method->vararg));
				f->cc = method->cc;
				f->storage = method->vis;

				builder.block = f->appendBlock("entry");
				curParams = &method->params;

				for (const auto& var : method->variables)
					emitVariable(var.get());

				emitBlock(&method->body);

				if (!builder.block->getTerminator()) {
					if (method->returnType->kind != TypeKind::Void)
						ctx.diag.fatal({ fsrc, method->line, method->column }, ErrorCode::ControlFlowError, "control reaches end of non-void function '%s'", method->name.c());
					else {
						if (f->hasAttribute(AST::FunctionAttribute::NoReturn)) builder.unreachable();
						else builder.ret(nullptr);
					}
				}

				curParams = nullptr;
				builder.block = nullptr;
			} else if (auto* method = AST::nodecast<AST::FunctionImportNode>(member)) {
				mir::Function* f = module->addFunction(std::format("{}_{}", node->type->name, method->name).c_str(), ctx.types.Function(method->returnType, argTypes, method->vararg));
				f->cc = method->cc;
			}
		}
	}

} // namespace tea
