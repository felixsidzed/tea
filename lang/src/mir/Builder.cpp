#include "mir/mir.h"

#include "core/tea.h"

// TODO:	more constant folding
//			more safety checks
// !TODO: actually implicitly do what Type::equals expects us to do

namespace tea::mir {

	Instruction* Builder::ret(Value* val) {
		val = implicit(((FunctionType*)block->parent->type)->returnType, val);

		Instruction* insn = block->body.emplace();
		insn->op = OpCode::Ret;
		if (val)
			insn->operands.push(val);
		return insn;
	}

	Value* Builder::alloca_(Type* type, const char* name) {
		Instruction* insn = block->body.emplace();
		insn->op = OpCode::Alloca;

		insn->result = std::make_unique<Value>(ValueKind::Instruction, ctx.types.Pointer(type));
		insn->result->name = block->scope.add(name);

		return insn->result.get();
	}

	Instruction* Builder::store(Value* ptr, Value* val, bool volat) {
		Instruction* insn = block->body.emplace();
		insn->op = OpCode::Store;
		insn->operands.emplace(ptr);
		insn->operands.emplace(val);

		insn->extra = volat;

		return insn;
	}

	Value* Builder::load(Value* ptr, const char* name, bool volat) {
		Instruction* insn = block->body.emplace();
		insn->op = OpCode::Load;
		insn->operands.emplace(ptr);

		insn->extra = volat;

		insn->result = std::make_unique<Value>(ValueKind::Instruction, ((PointerType*)ptr->type)->pointee);
		insn->result->name = block->scope.add(name);

		return insn->result.get();
	}

	Value* Builder::cast(Value* val, Type* targetType, const char* name) {
		if (val->type == targetType)
			return val;

		Module* module = block->parent->parent;
		if (val->kind == ValueKind::Constant) {
			ConstantKind ck = (ConstantKind)val->subclassData;

			if (ck == ConstantKind::Number) {
				ConstantNumber* num = (ConstantNumber*)val;

				if (val->type->isFloat()) {
					if (targetType->isFloat())
						return module->constnum<double>(num->getDouble(), targetType->kind == TypeKind::Float ? 32 : 64);
					else if (targetType->isNumeric())
						return module->constnum(num->getInteger(), num->getBitwidth(), targetType->sign);
				} else if (val->type->isNumeric()) {
					if (targetType->isFloat())
						return module->constnum<double>(num->getDouble(), targetType->kind == TypeKind::Float ? 32 : 64);
					else if (targetType->isNumeric()) {
						uint8_t width = 0;
						switch (targetType->kind) {
							case TypeKind::Bool:  width = 1;   break;
							case TypeKind::Char:  width = 8;   break;
							case TypeKind::Short: width = 16;  break;
							case TypeKind::Int:   width = 32;  break;
							case TypeKind::Long:  width = 64;  break;
							default:                         break;
						}
						return module->constnum(num->getInteger(), width, targetType->sign);
					} else if (targetType->kind == TypeKind::Pointer)
						return module->constptr(((PointerType*)targetType)->pointee, num->getInteger());
				}
			} else if (ck == ConstantKind::Pointer) {
				uintptr_t value = ((ConstantPointer*)val)->value;
				if (targetType->kind == TypeKind::Pointer)
					return module->constptr(((PointerType*)targetType)->pointee, value);
				else if (targetType->isNumeric()) {
					uint8_t width = 0;
					switch (targetType->kind) {
						case TypeKind::Bool:  width = 1;   break;
						case TypeKind::Char:  width = 8;   break;
						case TypeKind::Short: width = 16;  break;
						case TypeKind::Int:   width = 32;  break;
						case TypeKind::Long:  width = 64;  break;
						default:                         break;
					}
					return module->constnum(value, width, targetType->sign);
				}
			}
		}

		Instruction* insn = block->body.emplace();
		insn->op = OpCode::Cast;
		insn->operands.emplace(val);

		insn->result = std::make_unique<Value>(ValueKind::Instruction, targetType);
		insn->result->name = block->scope.add(name);
		insn->result->type = targetType;

		return insn->result.get();
	}

	Value* Builder::globalString(const tea::string& val) {
		Module* module = block->parent->parent;
		ConstantString* str = module->conststr(val);

		Global* g = block->parent->parent->addGlobal("", str->type, str);
		g->storage = StorageClass::Private;

		ConstantNumber* zero = module->constnum(0, 32);
		Value* indicies[] = { zero, zero };
		return gep(g, indicies, 2, "");
	}

	Value* Builder::binop(OpCode op, Value* lhs, Value* rhs, const char* name) {
		if (op < OpCode::Not || op > OpCode::Shr || (rhs && !lhs->type->equals(rhs->type)))
			return nullptr;

		rhs = implicit(lhs->type, rhs);

		Instruction* insn = block->body.emplace();
		insn->op = op;
		insn->operands.emplace(lhs);
		if (rhs) insn->operands.emplace(rhs);

		insn->result = std::make_unique<Value>(ValueKind::Instruction, lhs->type);
		insn->result->name = block->scope.add(name);

		return insn->result.get();
	}

	Value* Builder::arithm(OpCode op, Value* lhs, Value* rhs, const char* name) {
		if (op < OpCode::Add || op > OpCode::Mod || !lhs->type->equals(rhs->type))
			return nullptr;

		rhs = implicit(lhs->type, rhs);

		Module* module = block->parent->parent;
		if (lhs->kind == ValueKind::Constant && rhs->kind == ValueKind::Constant) {
			uint8_t width = ((ConstantNumber*)lhs)->getBitwidth();
			if (lhs->type->isNumeric() && rhs->type->isNumeric()) {
				uint64_t lnum = ((ConstantNumber*)lhs)->getInteger();
				uint64_t rnum = ((ConstantNumber*)rhs)->getInteger();
				switch (op) {
				case OpCode::Add: return module->constnum(lnum + rnum, width, lhs->type->sign);
				case OpCode::Sub: return module->constnum(lnum - rnum, width, lhs->type->sign);
				case OpCode::Mul: return module->constnum(lnum * rnum, width, lhs->type->sign);
				case OpCode::Div: return module->constnum(lnum / rnum, width, lhs->type->sign);
				case OpCode::Mod: return module->constnum(lnum % rnum, width, lhs->type->sign);
				default: TEA_UNREACHABLE();
				}
			} else if (lhs->type->isFloat() && rhs->type->isFloat()) {
				double lnum = ((ConstantNumber*)lhs)->getDouble();
				double rnum = ((ConstantNumber*)rhs)->getDouble();
				switch (op) {
				case OpCode::Add: return module->constnum<double>(lnum + rnum, width, lhs->type->sign);
				case OpCode::Sub: return module->constnum<double>(lnum - rnum, width, lhs->type->sign);
				case OpCode::Mul: return module->constnum<double>(lnum * rnum, width, lhs->type->sign);
				case OpCode::Div: return module->constnum<double>(lnum / rnum, width, lhs->type->sign);
				default: break;
				}
			}
			return nullptr;
		} else {
			Instruction* insn = block->body.emplace();
			insn->op = op;
			insn->operands.emplace(lhs);
			insn->operands.emplace(rhs);

			insn->result = std::make_unique<Value>(ValueKind::Instruction, lhs->type);
			insn->result->name = block->scope.add(name);

			return insn->result.get();
		}
	}

	Instruction* Builder::unreachable() {
		Instruction* insn = block->body.emplace();
		insn->op = OpCode::Unreachable;
		return insn;
	}

	Value* Builder::gep(Value* ptr, Value* idx, const char* name) {
		if (
			idx->kind == ValueKind::Constant &&
			idx->type->isNumeric() &&
			ptr->type->kind == TypeKind::Pointer &&
			((PointerType*)ptr->type)->pointee->kind == TypeKind::Struct
		) {
			Module* module = block->parent->parent;
			Instruction* insn = block->body.emplace();
			insn->op = OpCode::GetElementPtr;
			insn->operands.emplace(ptr);
			insn->operands.emplace(module->constnum(0, 32));
			insn->operands.emplace(idx);

			StructType* st = (StructType*)(((PointerType*)ptr->type)->pointee);

			insn->result = std::make_unique<Value>(ValueKind::Instruction, ctx.types.Pointer(st->body[(uint32_t)((ConstantNumber*)idx)->getInteger()], false));
			insn->result->name = block->scope.add(name);

			return insn->result.get();
		}

		return gep(ptr, &idx, 1, name);
	}

	Value* Builder::gep(Value* ptr, Value** indicies, uint32_t n, const char* name) {
		if (!ptr->type->isIndexable() || !indicies || !n || !name)
			return nullptr;

		Instruction* insn = block->body.emplace();
		insn->op = OpCode::GetElementPtr;
		insn->operands.emplace(ptr);

		Type* ty = ptr->type;
		for (uint32_t i = 0; i < n; i++) {
			Value* idx = indicies[i];
			if (!idx->type->isNumeric())
				return nullptr;

			insn->operands.emplace(idx);
			ty = ty->getElementType();
		}

		insn->result = std::make_unique<Value>(ValueKind::Instruction, ctx.types.Pointer(ty));
		insn->result->name = block->scope.add(name);

		return insn->result.get();
	}

	Instruction* Builder::br(BasicBlock* b, bool change) {
		Instruction* insn = block->body.emplace();
		insn->op = OpCode::Br;
		insn->operands.emplace((Value*)b);

		if (change)
			block = b;

		return insn;
	}

	Value* Builder::call(Value* func, Value* arg, const char* name) {
		return call(func, &arg, 1, name);
	}

	Value* Builder::call(Value* func, Value** args, uint32_t n, const char* name) {
		FunctionType* ft = (FunctionType*)func->type;
		uint32_t fixedCount = ft->params.size;

		if (ft->extra) {
			for (uint32_t i = fixedCount; i < n; i++) {
				Type* ty = args[i]->type;

				if (ty->kind == TypeKind::Float)
					args[i] = cast(args[i], ctx.types.Double(), "");
				else if (ty->kind == TypeKind::Bool || ty->kind == TypeKind::Char || ty->kind == TypeKind::Short)
					args[i] = cast(args[i], ctx.types.Int(), "");
			}
		}

		tea::vector<Value*> args2;
		for (uint32_t i = 0; i < n; i++)
			args2.emplace(implicit(ft->params[i], args[i]));

		Instruction* insn = block->body.emplace();
		insn->op = OpCode::Call;

		insn->operands.emplace(func);
		for (uint32_t i = 0; i < n; i++)
			insn->operands.emplace(args2[i]);

		Type* retType = ft->returnType;
		if (retType->kind != TypeKind::Void) {
			insn->result = std::make_unique<Value>(ValueKind::Instruction, retType);
			insn->result->name = block->scope.add(name);
		}

		return insn->result.get();
	}

	Value* Builder::icmp(ICmpPredicate pred, Value* lhs, Value* rhs, const char* name) {
		if (!lhs->type->isNumeric() || !rhs->type->isNumeric())
			return nullptr;

		Module* module = block->parent->parent;
		if (lhs->kind == ValueKind::Constant && rhs->kind == ValueKind::Constant) {
			if (lhs->type->sign) {
				int64_t lnum = (int64_t)((ConstantNumber*)lhs)->getInteger();
				int64_t rnum = (int64_t)((ConstantNumber*)rhs)->getInteger();
				switch (pred) {
				case ICmpPredicate::EQ: return module->constnum(lnum == rnum, 1);
				case ICmpPredicate::NEQ: return module->constnum(lnum != rnum, 1);
				case ICmpPredicate::SGT: return module->constnum(lnum > rnum, 1);
				case ICmpPredicate::SGE: return module->constnum(lnum >= rnum, 1);
				case ICmpPredicate::SLT: return module->constnum(lnum < rnum, 1);
				case ICmpPredicate::SLE: return module->constnum(lnum <= rnum, 1);
				default: break;
				}
			}

			uint64_t lnum = ((ConstantNumber*)lhs)->getInteger();
			uint64_t rnum = ((ConstantNumber*)rhs)->getInteger();
			switch (pred) {
			case ICmpPredicate::EQ: return module->constnum(lnum == rnum, 1);
			case ICmpPredicate::NEQ: return module->constnum(lnum != rnum, 1);
			case ICmpPredicate::UGT: return module->constnum(lnum > rnum, 1);
			case ICmpPredicate::UGE: return module->constnum(lnum >= rnum, 1);
			case ICmpPredicate::ULT: return module->constnum(lnum < rnum, 1);
			case ICmpPredicate::ULE: return module->constnum(lnum <= rnum, 1);
			default: break;
			}
		} else {
			Instruction* insn = block->body.emplace();
			insn->op = OpCode::ICmp;
			insn->operands.emplace(lhs);
			insn->operands.emplace(rhs);
			insn->extra = (uint32_t)pred;

			insn->result = std::make_unique<Value>(ValueKind::Instruction, ctx.types.Bool());
			insn->result->name = block->scope.add(name);

			return insn->result.get();
		}
		return nullptr;
	}

	Value* Builder::fcmp(FCmpPredicate pred, Value* lhs, Value* rhs, const char* name) {
		if (!lhs->type->isFloat() || !rhs->type->isFloat())
			return nullptr;

		Module* module = block->parent->parent;
		if (lhs->kind == ValueKind::Constant && rhs->kind == ValueKind::Constant) {
			double lnum = ((ConstantNumber*)lhs)->getDouble();
			double rnum = ((ConstantNumber*)rhs)->getDouble();
			switch (pred) {
			case FCmpPredicate::OEQ: return module->constnum(lnum == rnum, 1);
			case FCmpPredicate::ONEQ: return module->constnum(lnum != rnum, 1);
			case FCmpPredicate::OGT: return module->constnum(lnum > rnum, 1);
			case FCmpPredicate::OGE: return module->constnum(lnum >= rnum, 1);
			case FCmpPredicate::OLT: return module->constnum(lnum < rnum, 1);
			case FCmpPredicate::OLE: return module->constnum(lnum <= rnum, 1);
			case FCmpPredicate::TRUE: return module->constnum(1, 1);
			case FCmpPredicate::FALSE: return module->constnum(0, 1);
			default: return nullptr;
			}
		} else {
			Instruction* insn = block->body.emplace();
			insn->op = OpCode::FCmp;
			insn->operands.emplace(lhs);
			insn->operands.emplace(rhs);
			insn->extra = (uint32_t)pred;

			insn->result = std::make_unique<Value>(ValueKind::Instruction, ctx.types.Bool());
			insn->result->name = block->scope.add(name);

			return insn->result.get();
		}
		return nullptr;
	}

	Instruction* Builder::cbr(Value* pred, BasicBlock* truthy, BasicBlock* falsy) {
		if (pred->type->kind != TypeKind::Bool)
			return nullptr;

		Instruction* insn = block->body.emplace();
		insn->op = OpCode::CondBr;
		insn->operands.emplace(pred);
		insn->operands.emplace((Value*)truthy);
		insn->operands.emplace((Value*)falsy);

		return insn;
	}

	Value* Builder::getVarArg(Type* type, Value* index, const char* name) {
		if (index->type->kind != TypeKind::Int)
			return nullptr;

		Instruction* insn = block->body.emplace();
		insn->op = OpCode::GetVarArg;
		insn->operands.emplace(index);

		insn->result = std::make_unique<Value>(ValueKind::Instruction, type);
		insn->result->name = block->scope.add(name);

		return insn->result.get();
	}

	Value* Builder::implicit(Type* expected, Value* got) {
		if (!got || got->type == expected || (got->type->kind == expected->kind && got->type->getElementType() == expected->getElementType()))
			return got;
		if (expected->equals(got->type))
			return cast(got, expected, "implicit");
		return got;
	}

} // namespace tea::mir
