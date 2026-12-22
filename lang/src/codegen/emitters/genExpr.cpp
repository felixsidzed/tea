#include "codegen.h"

#include "core/tea.h"

#include "frontend/AST.h"
#include "frontend/Lexer.h"

namespace tea {

	mir::Value* CodeGen::expr2bool(mir::Value* pred) {
		if (pred->type->kind != TypeKind::Bool) {
			switch (pred->type->kind) {
			case TypeKind::Int:
				pred = builder.icmp(
					mir::ICmpPredicate::NEQ, pred,
					module->constnum(0, module->getSize(pred->type) * 8, pred->type->sign), ""
				);
				break;

			case TypeKind::Float:
			case TypeKind::Double:
				pred = builder.fcmp(
					mir::FCmpPredicate::ONEQ, pred,
					module->constnum<double>(0.0, module->getSize(pred->type) * 8, pred->type->sign), ""
				);
				break;

			default:
				break;
			}
		}
		return pred;
	}

	mir::Value* CodeGen::emitExpression(const AST::ExpressionNode* node, EmissionFlags flags, uint32_t* asRef) {
		switch (node->getEKind()) {
		case AST::ExprKind::String: {
			const AST::LiteralNode* literal = (const AST::LiteralNode*)node;
			if (flags.has(EmissionFlags::Constant)) {
				mir::ConstantString* str = module->conststr(literal->value);
				return module->addGlobal("", str->type, str);
			} else
				return builder.globalString(literal->value);
		}

		case AST::ExprKind::Char: {
			const AST::LiteralNode* literal = (const AST::LiteralNode*)node;
			return module->constnum(literal->value[0], 8);
		}

		case AST::ExprKind::Int: {
			const AST::LiteralNode* literal = (const AST::LiteralNode*)node;
			uint64_t val = std::stoull(std::string(literal->value.c(), literal->value.length()), nullptr, 0);
			return module->constnum(val, 32, node->type->sign);
		}

		case AST::ExprKind::Double:
		case AST::ExprKind::Float: {
			const AST::LiteralNode* literal = (const AST::LiteralNode*)node;
			return module->constnum<double>(
				std::stod(std::string(literal->value.c(), literal->value.length()), nullptr),
				node->getEKind() == AST::ExprKind::Float ? 32 : 64,
				false
			);
		}

		case AST::ExprKind::Identf: {
			const AST::LiteralNode* literal = (const AST::LiteralNode*)node;

			if (literal->value == "true")
				return module->constnum(1, 1);
			else if (literal->value == "false")
				return module->constnum(0, 1);
			else if (literal->value == "null")
				return module->constptr(ctx.types.Void(), 0);

			{
				mir::Function* f = module->getNamedFunction(literal->value);
				if (f) {
					if (!flags.has(EmissionFlags::Callee) && f->hasattr(mir::FunctionAttribute::Inline))
						ctx.diag.fatal({ fsrc, literal->line, literal->column }, ErrorCode::BadStatement, "inlined functions may only be called");
					return f;
				}
			}

			{
				mir::Global* g = module->getNamedGlobal(literal->value);
				if (g) {
					if (flags.has(EmissionFlags::Constant)) {
						if (g->initializer && g->type->constant) // TODO: should we not allow this on @volatile? since volatile means the value changes without the c0mpiler knowing
							return g->initializer;
						else
							ctx.diag.fatal({ fsrc, literal->line, literal->column }, ErrorCode::NonConstantExpression, "value is not a constant expression");
					}

					if (asRef) {
						*asRef = true + g->hasattr(mir::GVAttribute::Volatile);
						return g;
					} else {
						mir::Value* value = nullptr;
						if (g->type->kind == TypeKind::Array) {
							mir::ConstantNumber* zero = module->constnum(0, 32);
							mir::Value* idx[] = { zero, zero };
							value = builder.gep(g, idx, 2, "");
						} else
							value = builder.load(g, "", g->hasattr(mir::GVAttribute::Volatile));

						return value;
					}
				}
			} if (curParams) {
				uint32_t i = 0;
				for (const auto& [_, name] : *curParams) {
					if (literal->value == name) {
						mir::Value* val = builder.block->parent->getParam(i);
						if (asRef) {
							*asRef = true;
							mir::Value* ref = builder.alloca_(val->type, "");
							builder.store(ref, val);
							return ref;
						}
						return val;
					}
					i++;
				}
			} if (auto* it = locals.find(literal->value)) {
				if (flags.has(EmissionFlags::Constant)) {
					if (it->initializer && it->allocated->type->getElementType()->constant) // TODO: see line 90
						return it->initializer;
					else
						ctx.diag.fatal({ fsrc, literal->line, literal->column }, ErrorCode::NonConstantExpression, "value is not a constant expression");
				}

				if (asRef) {
					*asRef = true + it->hasattr(mir::VariableAttribute::Volatile);
					return it->allocated;
				} else {
					if (!it->loaded) {
						if (it->allocated->type->getElementType()->kind == TypeKind::Array) {
							mir::ConstantNumber* zero = module->constnum(0, 32);
							mir::Value* idx[] = { zero, zero };
							it->loaded = builder.gep(it->allocated, idx, 2, "");
						} else
							it->loaded = builder.load(it->allocated, literal->value.c(), it->hasattr(mir::VariableAttribute::Volatile));

					}
					return it->loaded;
				}
			}

			ctx.diag.fatal({ fsrc, literal->line, literal->column }, ErrorCode::UndefinedSymbol, "use of undefined symbol '%s'", literal->value.c());
		} break;

		case AST::ExprKind::Call: {
			if (flags.has(EmissionFlags::Constant))
				ctx.diag.fatal({ fsrc, node->line, node->column }, ErrorCode::NonConstantExpression, "value is not a constant expression");

			const AST::CallNode* call = (const AST::CallNode*)node;
			mir::Value* callee = emitExpression(call->callee.get(), EmissionFlags::Callee);

			mir::ValueList args;

			if (self) {
				args.emplace(self);
				self = nullptr;
			}

			for (const auto& arg : call->args)
				args.emplace(emitExpression(arg.get()));

			// TODO: improve
			if (callee->kind == mir::ValueKind::Function && ((mir::Function*)callee)->hasattr(mir::FunctionAttribute::Inline)) {
				mir::Function* func = (mir::Function*)callee;
				mir::Function* curFunc = builder.block->parent;

				mir::Value* retVal = nullptr;
				tea::umap<const mir::Value*, mir::Value*> valueMap;
				tea::umap<const mir::BasicBlock*, mir::BasicBlock*> blockMap;

				for (uint32_t i = 0; i < func->params.size; i++)
					valueMap[func->params[i].get()] = args[i];

				for (const auto& block : func->blocks)
					blockMap[block.get()] = curFunc->appendBlock(tea::string("inlined.") + block->name);
				builder.br(blockMap.data.data[0].second);

				for (const auto& block : func->blocks) {
					mir::BasicBlock* bb = blockMap[block.get()];
					bb->body.reserve(block->body.size);

					for (const auto& insn : block->body) {
						mir::Instruction cloned;
						cloned.op = insn.op;
						cloned.extra = insn.extra;
						cloned.operands = insn.operands;

						for (uint32_t i = 0; i < cloned.operands.size; i++) {
							mir::Value* old = cloned.operands[i];

							if (old->kind == mir::ValueKind::Parameter || old->kind == mir::ValueKind::Instruction)
								cloned.operands[i] = valueMap[old];
						}

						if (insn.result && insn.result->kind != mir::ValueKind::Null) {
							auto clonedRes = std::make_unique<mir::Value>(insn.result->kind, insn.result->type);
							clonedRes->name = insn.result->name;
							valueMap[insn.result.get()] = clonedRes.get();
							cloned.result = std::move(clonedRes);
						}

						bb->body.push(std::move(cloned));
					}
				}

				for (const auto& block : func->blocks) {
					mir::BasicBlock* bb = blockMap[block.get()];

					mir::Instruction* term = &bb->body.data[bb->body.size - 1];
					switch (term->op) {
					case mir::OpCode::Br: {
						term->operands[0] = (mir::Value*)blockMap[(const mir::BasicBlock*)term->operands[0]];
						break;
					}
					case mir::OpCode::CondBr: {
						term->operands[1] = (mir::Value*)blockMap[(const mir::BasicBlock*)term->operands[1]];
						term->operands[2] = (mir::Value*)blockMap[(const mir::BasicBlock*)term->operands[2]];
						break;
					}
					case mir::OpCode::Ret: {
						if (!term->operands.empty()) {
							// the hope is that if the return value isnt mapped then its a global/constant
							if (auto* it = valueMap.find(term->operands[0]))
								retVal = *it;
							else retVal = term->operands[0];
						}

						term->op = mir::OpCode::Nop;
						term->operands.clear();
						break;
					}
					default:
						break;
					}
				}

				return retVal;

			} else {
				mir::Value* call = builder.call(callee, args.data, args.size, "");
				if (callee->kind == mir::ValueKind::Function && ((mir::Function*)callee)->hasattr(mir::FunctionAttribute::Inline))
					builder.unreachable();
				return call;
			}
		} break;

		case AST::ExprKind::Add:
		case AST::ExprKind::Sub:
		case AST::ExprKind::Mul:
		case AST::ExprKind::Div: {
			const AST::BinaryExprNode* be = (const AST::BinaryExprNode*)node;

			EmissionFlags flags2;
			if (flags.has(EmissionFlags::Constant)) flags2.set(EmissionFlags::Constant);
			mir::Value* lhs = emitExpression(be->lhs.get(), flags2);
			mir::Value* rhs = emitExpression(be->rhs.get(), flags2);

			if (flags.has(EmissionFlags::Constant) && (lhs->kind != mir::ValueKind::Constant || rhs->kind != mir::ValueKind::Constant))
				ctx.diag.fatal({ fsrc, node->line, node->column }, ErrorCode::NonConstantExpression, "value is not a constant expression");

			switch (node->getEKind()) {
			case AST::ExprKind::Add:
				return builder.arithm(mir::OpCode::Add, lhs, rhs, "");
			case AST::ExprKind::Sub:
				return builder.arithm(mir::OpCode::Sub, lhs, rhs, "");
			case AST::ExprKind::Mul:
				return builder.arithm(mir::OpCode::Mul, lhs, rhs, "");
			case AST::ExprKind::Div:
				return builder.arithm(mir::OpCode::Div, lhs, rhs, "");
			default:
				break;
			}
		} break;

		case AST::ExprKind::Eq:
		case AST::ExprKind::Neq:
		case AST::ExprKind::Lt:
		case AST::ExprKind::Le:
		case AST::ExprKind::Gt:
		case AST::ExprKind::Ge: {
			const AST::BinaryExprNode* be = (const AST::BinaryExprNode*)node;

			mir::Value* lhs = emitExpression(be->lhs.get());
			mir::Value* rhs = emitExpression(be->rhs.get());

			if (flags.has(EmissionFlags::Constant) && (lhs->kind != mir::ValueKind::Constant || rhs->kind != mir::ValueKind::Constant))
				ctx.diag.fatal({ fsrc, node->line, node->column }, ErrorCode::NonConstantExpression, "value is not a constant expression");

			if (lhs->type->isFloat() || rhs->type->isFloat()) {
				mir::FCmpPredicate pred;
				switch (node->getEKind()) {
				case AST::ExprKind::Eq:  pred = mir::FCmpPredicate::OEQ; break;
				case AST::ExprKind::Neq: pred = mir::FCmpPredicate::ONEQ; break;
				case AST::ExprKind::Lt:  pred = mir::FCmpPredicate::OLT; break;
				case AST::ExprKind::Le:  pred = mir::FCmpPredicate::OLE; break;
				case AST::ExprKind::Gt:  pred = mir::FCmpPredicate::OGT; break;
				case AST::ExprKind::Ge:  pred = mir::FCmpPredicate::OGE; break;
				default: TEA_UNREACHABLE();
				}
				return builder.fcmp(pred, lhs, rhs, "");
			} else {
				mir::ICmpPredicate pred;
				switch (node->getEKind()) {
				case AST::ExprKind::Eq:  pred = mir::ICmpPredicate::EQ; break;
				case AST::ExprKind::Neq: pred = mir::ICmpPredicate::NEQ; break;
				case AST::ExprKind::Lt:  pred = node->type->sign ? mir::ICmpPredicate::SLT : mir::ICmpPredicate::ULT; break;
				case AST::ExprKind::Le:  pred = node->type->sign ? mir::ICmpPredicate::SLE : mir::ICmpPredicate::ULE; break;
				case AST::ExprKind::Gt:  pred = node->type->sign ? mir::ICmpPredicate::SGT : mir::ICmpPredicate::UGT; break;
				case AST::ExprKind::Ge:  pred = node->type->sign ? mir::ICmpPredicate::SGE : mir::ICmpPredicate::UGE; break;
				default: TEA_UNREACHABLE();
				}
				return builder.icmp(pred, lhs, rhs, "");
			}
		} break;

		case AST::ExprKind::Ref: {
			uint32_t isRef = false;
			mir::Value* ref = emitExpression(((AST::UnaryExprNode*)node)->value.get(), EmissionFlags::None, &isRef);
			if (!isRef)
				ctx.diag.fatal({ fsrc, node->line, node->column }, ErrorCode::BadStatement, "cannot reference value");

			return ref;
		} break;
		case AST::ExprKind::Deref: {
			mir::Value* value = emitExpression(((AST::UnaryExprNode*)node)->value.get());
			if (asRef) {
				*asRef = true;
				return value;
			}
			return builder.load(value , "");
		}
		
		case AST::ExprKind::Not:
			return builder.binop(mir::OpCode::Not, expr2bool(emitExpression(((AST::UnaryExprNode*)node)->value.get())), nullptr, "");
		case AST::ExprKind::And:
			return builder.binop(mir::OpCode::And,
				emitExpression(((AST::BinaryExprNode*)node)->lhs.get()),
				emitExpression(((AST::BinaryExprNode*)node)->rhs.get()),
				""
			);
		case AST::ExprKind::Or:
			return builder.binop(mir::OpCode::Or,
				emitExpression(((AST::BinaryExprNode*)node)->lhs.get()),
				emitExpression(((AST::BinaryExprNode*)node)->rhs.get()),
				""
			);

		case AST::ExprKind::Cast: {
			mir::Value* val = emitExpression(((AST::UnaryExprNode*)node)->value.get());
			if (flags.has(EmissionFlags::Constant) && val->kind != mir::ValueKind::Constant)
				ctx.diag.fatal({ fsrc, node->line, node->column }, ErrorCode::NonConstantExpression, "value is not a constant expression");
			return builder.cast(val, node->type, "");
		} break;

		case AST::ExprKind::Index: {
			AST::BinaryExprNode* be = (AST::BinaryExprNode*)node;

			mir::ValueList indices;
			AST::ExpressionNode* lhs = be->lhs.get();

			while (lhs->getEKind() == AST::ExprKind::Index) {
				auto* nested = (AST::BinaryExprNode*)lhs;
				indices.emplace(emitExpression(nested->rhs.get()));
				lhs = nested->lhs.get();
			}

			mir::Value* base = emitExpression(lhs);
			indices.emplace(emitExpression(be->rhs.get()));

			std::reverse(indices.begin(), indices.end());

			mir::Value* el = builder.gep(base, indices.data, indices.size, "");
			if (asRef) {
				*asRef = true;
				return el;
			}
			return builder.load(el, "");
		} break;

		case AST::ExprKind::Array: {
			AST::ArrayNode* arr = (AST::ArrayNode*)node;

			mir::ValueList values;
			for (const auto& val : arr->values)
				values.emplace(emitExpression(val.get()));

			return module->constarr(arr->type->getElementType(), values.data, values.size);
		} break;

		case AST::ExprKind::Assignment: {
			AST::AssignmentNode* assign = (AST::AssignmentNode*)node;

			uint32_t isRef = false;
			mir::Value* lhs = emitExpression(assign->lhs.get(), EmissionFlags::None, &isRef);
			mir::Value* rhs = emitExpression(assign->rhs.get());

			Type* aactualType = lhs->type->getElementType();

			if (!isRef || aactualType->constant)
				ctx.diag.fatal({ fsrc, node->line, node->column }, ErrorCode::BadStatement, "cannot assign to a value of type '%s'", aactualType->str().c());

			bool volat = (isRef & 2) != 0;
			if (assign->compoundOp != 0) {
				mir::Value* cur = builder.load(lhs, "", volat);
				switch ((TokenKind)assign->compoundOp) {
				case TokenKind::Add: rhs = builder.arithm(mir::OpCode::Add, cur, rhs, ""); break;
				case TokenKind::Sub: rhs = builder.arithm(mir::OpCode::Sub, cur, rhs, ""); break;
				case TokenKind::Div: rhs = builder.arithm(mir::OpCode::Div, cur, rhs, ""); break;
				case TokenKind::Star: rhs = builder.arithm(mir::OpCode::Mul, cur, rhs, ""); break;
				default:
					ctx.diag.fatal({ fsrc, node->line, node->column }, ErrorCode::BadStatement, "invalid compound operator in assigment");
				}
			}

			builder.store(lhs, builder.cast(rhs, aactualType, ""), volat);
			return lhs;
		} break;

		case AST::ExprKind::Band:
		case AST::ExprKind::Bor:
		case AST::ExprKind::Bxor:
		case AST::ExprKind::Shl:
		case AST::ExprKind::Shr: {
			const AST::BinaryExprNode* be = (const AST::BinaryExprNode*)node;

			mir::Value* lhs = emitExpression(be->lhs.get());
			mir::Value* rhs = emitExpression(be->rhs.get());

			if (flags.has(EmissionFlags::Constant) && (lhs->kind != mir::ValueKind::Constant || rhs->kind != mir::ValueKind::Constant))
				ctx.diag.fatal({ fsrc, node->line, node->column }, ErrorCode::NonConstantExpression, "value is not a constant expression");

			switch (node->getEKind()) {
			case AST::ExprKind::Band: return builder.binop(mir::OpCode::And, lhs, rhs, "");
			case AST::ExprKind::Bor: return builder.binop(mir::OpCode::Or, lhs, rhs, "");
			case AST::ExprKind::Bxor: return builder.binop(mir::OpCode::Xor, lhs, rhs, "");
			case AST::ExprKind::Shl: return builder.binop(mir::OpCode::Shl, lhs, rhs, "");
			case AST::ExprKind::Shr: return builder.binop(mir::OpCode::Shr, lhs, rhs, "");
			default: break;
			}
		} break;

		case AST::ExprKind::FieldIndex: {
			if (flags.has(EmissionFlags::Constant))
				ctx.diag.fatal({ fsrc, node->line, node->column }, ErrorCode::NonConstantExpression, "value is not a constant expression");

			const AST::BinaryExprNode* be = (const AST::BinaryExprNode*)node;

			uint32_t isRef = false;
			mir::Value* lhs = emitExpression(be->lhs.get(), EmissionFlags::None, &isRef);
			if (!isRef)
				ctx.diag.fatal({ fsrc, be->line, be->column }, ErrorCode::UnableToDeduceType, "cannot index a value of type '%s'", lhs->type->str().c());

			const tea::string& name = ((const AST::LiteralNode*)be->rhs.get())->value;

			uint32_t i = 0;
			const StructType* st = (const StructType*)lhs->type->getElementType();
			const AST::ClassNode* cls = *structMap.find(st);
			for (const auto& field : cls->fields) {
				if (field->name == name) {
					mir::Value* val = builder.gep(lhs, module->constnum(i, 32), "");
					if (asRef) {
						*asRef = true + field->hasattr(mir::GVAttribute::Volatile);
						return val;
					} else
						return builder.load(val, "", (isRef & 2) != 0);
				}
				i++;
			}

			for (const auto& method : cls->methods)
				if (method->name == name) {
					if (flags.has(EmissionFlags::Callee)) self = lhs;
					if (asRef) *asRef = true;
					return module->getNamedFunction(std::format("{}_{}", st->name, method->name).c_str());
				}
		} break;

		case AST::ExprKind::Attributed: {
			const AST::AttrExprNode* attr = (const AST::AttrExprNode*)node;
			if (attr->attr == AST::ExprAttribute::Consteval)
				// TODO: force optimize away // ?? consteval but not actually consteval GG // no ur wrong since mir does consteval internally on constant operands // not guranteed btw --//
				return emitExpression(attr->expr.get(), EmissionFlags::Constant);
			else if (attr->attr == AST::ExprAttribute::Sizeof)
				return module->constnum(module->getSize(emitExpression(attr->expr.get())->type), 64, false);
			else if (attr->attr == AST::ExprAttribute::Alignof)
				return module->constnum(module->getAlignment(emitExpression(attr->expr.get())->type), 64, false);
		} break;

		default:
			ctx.diag.fatal({ fsrc, node->line, node->column }, ErrorCode::BadStatement, "unknown expression %d", node->extra);
			TEA_UNREACHABLE();
		}

		return nullptr;
	}

} // namespace tea
