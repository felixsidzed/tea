#include "codegen.h"

#include "core/tea.h"
#include "frontend/AST.h"
#include "mir/mir.h"

namespace tea {

	using namespace frontend;

	std::unique_ptr<mir::Module> CodeGen::emit(uint32_t fsrc_, const AST::Tree& tree, const Options& options) {
		if (module || builder.block)
			ctx.diag.fatal(TEA_NO_SOURCELOC, ErrorCode::InternalError, "code generation attempted to invoke itself recursively");
		fsrc = fsrc_;

		module = std::make_unique<mir::Module>(ctx, "[module]");
		module->target = options.target;
		module->dl = options.dl;

		for (const auto& node : tree) {
			switch (node->kind) {
			case AST::NodeKind::Function: {
				AST::FunctionNode* func = (AST::FunctionNode*)node.get();
				emitFunction(func, func->name);
			} break;

			case AST::NodeKind::GlobalVariable: {
				AST::GlobalVariableNode* gv = (AST::GlobalVariableNode*)node.get();

				mir::Value* init = gv->initializer ? emitExpression(gv->initializer.get(), EmissionFlags::Constant) : nullptr;
				if (init && init->kind == mir::ValueKind::Global) {
					init->name = gv->name;
					((mir::Global*)init)->storage = (AST::StorageClass)gv->extra;
					((mir::Global*)init)->subclassData = gv->attrs;
				} else {
					mir::Global* global = module->addGlobal(gv->name, gv->type, init);
					global->storage = (AST::StorageClass)gv->extra;
					((mir::Value*)global)->subclassData = gv->attrs;
				}
			} break;

			case AST::NodeKind::Class: {
				AST::ClassNode* cls = (AST::ClassNode*)node.get();
				structMap[cls->type] = cls;

				for (const auto& method : cls->methods)
					emitFunction(method.get(), std::format("{}_{}", cls->type->name, method->name).c_str());
			} break;

			case AST::NodeKind::Attribute: {
				const AST::AttributeNode* attr = (const AST::AttributeNode*)node.get();
				switch ((AST::GlobalAttribute)attr->extra) {
				case AST::GlobalAttribute::Module:
					if (attr->params.size != 1) {
						ctx.diag.fatal({ fsrc, node->line, node->column }, ErrorCode::ImportError, "too much or not enough parameters in @!module attribute");
						break;
					}

					if (attr->params[0]->getEKind() != AST::ExprKind::String) {
						ctx.diag.fatal({ fsrc, node->line, node->column }, ErrorCode::ImportError, "the first parameter must be a constant string");
						break;
					}

					curModuleName = ((AST::LiteralNode*)attr->params[0].get())->value.c();
					break;

				default:
					ctx.diag.fatal({ fsrc, node->line, node->column }, ErrorCode::BadStatement, "unknown root statement %d", node->kind);
				}
			} break;

			default:
				ctx.diag.fatal({ fsrc, node->line, node->column }, ErrorCode::BadStatement, "unknown root statement %d", node->kind);
			}
		}

		if (curModuleName) {
			for (const auto& g : module->body) {
				if (g->kind == mir::ValueKind::Function) {
					mir::Function* f = (mir::Function*)g.get();
					if (f->storage != mir::StorageClass::Public || f->linkName)
						continue;

					// pmo
					f->linkName = module->scope.add(std::format("{}_{}", curModuleName, f->name).c_str());
				}
			}
		}

		builder.block = nullptr;
		return std::move(module);
	}

	mir::Function* CodeGen::emitFunction(const AST::FunctionNode* node, const tea::string& name) {
		tea::vector<Type*> params;
		for (const auto& [ty, _] : node->params)
			params.emplace(ty);

		mir::Function* f = module->addFunction(name, ctx.types.Function(node->returnType, params, node->extra));
		f->subclassData = node->attrs;
		f->storage = node->vis;
		f->cc = node->cc;

		if (auto link = node->getattrparams(AST::FunctionAttribute::Link))
			f->linkName = ((AST::LiteralNode*)(*link->data).get())->value;

		if (node->body.empty())
			return f;

		builder.block = f->appendBlock("entry");
		curParams = &node->params;

		for (const auto& var : node->variables)
			emitVariable(var.get());
		emitBlock(&node->body);

		if (!builder.block->getTerminator()) {
			if (node->returnType->kind != TypeKind::Void)
				ctx.diag.fatal({ fsrc, node->line, node->column }, ErrorCode::ControlFlowError, "control reaches end of non-void function '%s'", node->name.c());
			else if (node->hasattr(AST::FunctionAttribute::NoReturn))
				builder.unreachable();
			else
				builder.ret(nullptr);
		}

		curParams = nullptr;
		builder.block = nullptr;
		return f;
	}

} // namespace tea
