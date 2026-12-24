#include "backends/LLVMLowering.h"

#include <algorithm>
#include <llvm-c/Types.h>

#include "core/Type.h"
#include "core/tea.h"

#include "llvm-c/Core.h"
#include "llvm-c/Analysis.h"
#include "llvm-c/TargetMachine.h"
#include "llvm-c/Transforms/PassBuilder.h"

#define lowerBasicBlock(x) blockMap[(const mir::BasicBlock*)(x)]

namespace tea::backend {

	static LLVMIntPredicate icmpPred2llvm[] = {
		LLVMIntEQ,
		LLVMIntNE,
		LLVMIntSGT,
		LLVMIntUGT,
		LLVMIntSGE,
		LLVMIntUGE,
		LLVMIntSLT,
		LLVMIntULT,
		LLVMIntSLE,
		LLVMIntULE
	};

	static LLVMRealPredicate fcmpPred2llvm[] = {
		LLVMRealOEQ,
		LLVMRealONE,
		LLVMRealOGT,
		LLVMRealOGE,
		LLVMRealOLT,
		LLVMRealOLE,
		LLVMRealPredicateTrue,
		LLVMRealPredicateFalse
	};

	static void removeDeadBlocks(LLVMValueRef func) {
		LLVMBasicBlockRef block = LLVMGetFirstBasicBlock(func);
		while (block) {
			LLVMBasicBlockRef nextBlock = LLVMGetNextBasicBlock(block);

			if (block != LLVMGetEntryBasicBlock(func)) {
				if (!LLVMGetFirstUse((LLVMValueRef)block)) {
					LLVMValueRef insn = LLVMGetFirstInstruction(block);
					while (insn) {
						LLVMValueRef nextInsn = LLVMGetNextInstruction(insn);
						LLVMInstructionEraseFromParent(insn);
						insn = nextInsn;
					}

					LLVMDeleteBasicBlock(block);
				}
			}

			block = nextBlock;
		}
	}

	LLVMLowering::LLVMLowering(tea::Context& ctx) : Lowering(ctx) {
		LLVMInitializeAllTargets();
		LLVMInitializeAllTargetMCs();
		LLVMInitializeAllTargetInfos();
		LLVMInitializeAllAsmPrinters();
		C = LLVMContextCreate();
	}

	LLVMLowering::~LLVMLowering() {
		LLVMContextDispose(C);
	}

	void LLVMLowering::lower(const mir::Module* module, Options options) {
		M = LLVMModuleCreateWithNameInContext(module->source.c(), C);
		this->options = options;

		char* err = nullptr;

		tea::string triple = module->target;
		if (triple.empty())
			triple = LLVMGetDefaultTargetTriple();

		std::string dl; {
			LLVMSetTarget(M, triple.c());

			if (module->dl.maxNativeBytes == 8)
				dl = "e-m:e-i64:64-f80:128-n8:16:32:64";
			else if (module->dl.maxNativeBytes == 4)
				dl = "e-m:e-p:32:32-i64:32-f80:32-n8:16:32";
			else
				dl = "e";

			if (module->dl.endian == (uint8_t)std::endian::big)
				dl[0] = 'E';

			LLVMSetDataLayout(M, dl.c_str());
		}

		LLVMTargetRef T = nullptr;
		if (LLVMGetTargetFromTriple(triple.c(), &T, &err))
			ctx.diag.fatal(TEA_NO_SOURCELOC, ErrorCode::InternalError, "%s", err);
		LLVMTargetMachineRef TM = LLVMCreateTargetMachine(
			T, triple.c(),
			"", "",
			LLVMCodeGenLevelDefault, LLVMRelocDefault, LLVMCodeModelDefault
		);
		if (!TM)
			ctx.diag.fatal(TEA_NO_SOURCELOC, ErrorCode::InternalError, "failed to create target machine");

		for (const auto& g : module->body) {
			switch (g->kind) {
			case mir::ValueKind::Global:
				lowerGlobal((const mir::Global*)g.get());
				break;

			case mir::ValueKind::Function: {
				const mir::Function* f = (const mir::Function*)g.get();
				if (!f->hasattr(mir::FunctionAttribute::Inline))
					removeDeadBlocks(lowerFunction(f));
			} break;

			default:
				TEA_UNREACHABLE();
			}
		}
		
		if (LLVMVerifyModule(M, LLVMReturnStatusAction, &err)) {
			if (options.dumpModule) LLVMDumpModule(M);
			ctx.diag.fatal(TEA_NO_SOURCELOC, ErrorCode::InternalError, "lowering failed: %s", err);
		}

		if (options.optLevel > 0) {
			char pipeline[] = "default<O0>";
			pipeline[9] += options.optLevel;

			LLVMErrorRef err = LLVMRunPasses(M, pipeline, TM, LLVMCreatePassBuilderOptions());
			if (err) LLVMDisposeErrorMessage(LLVMGetErrorMessage(err));
		}
		if (options.dumpModule) LLVMDumpModule(M);

		
		if (LLVMTargetMachineEmitToFile(TM, M, options.outfile, LLVMObjectFile, &err))
			ctx.diag.fatal(TEA_NO_SOURCELOC, ErrorCode::InternalError, "lowering failed: %s", err);

		LLVMDisposeModule(M);
		LLVMDisposeTargetMachine(TM);
	}

	LLVMTypeRef LLVMLowering::lowerType(const Type* ty) {
		switch (ty->kind) {
		case TypeKind::Void: return LLVMVoidTypeInContext(C);
		case TypeKind::Bool: return LLVMInt1TypeInContext(C);
		case TypeKind::Char: return LLVMInt8TypeInContext(C);
		case TypeKind::Short: return LLVMInt16TypeInContext(C);
		case TypeKind::Float: return LLVMFloatTypeInContext(C);
		case TypeKind::Int: return LLVMInt32TypeInContext(C);
		case TypeKind::Double: return LLVMDoubleTypeInContext(C);
		case TypeKind::Long: return LLVMInt64TypeInContext(C);
		case TypeKind::String: return LLVMPointerType(LLVMInt8TypeInContext(C), 0);
		case TypeKind::Pointer: return LLVMPointerType(lowerType(((PointerType*)ty)->pointee), 0);
		case TypeKind::Function: {
			FunctionType* ftype = (FunctionType*)ty;

			tea::vector<LLVMTypeRef> params;
			for (const auto& ty : ftype->params)
				params.emplace(lowerType(ty));
			return LLVMFunctionType(lowerType(ftype->returnType), params.data, params.size, ftype->extra);
		}
		case TypeKind::Array: {
			ArrayType* arr = (ArrayType*)ty;
			return LLVMArrayType(lowerType(arr->elementType), arr->extra);
		}
		case TypeKind::Struct: {
			StructType* st = (StructType*)ty;

			LLVMTypeRef ty = LLVMGetTypeByName2(C, st->name);
			if (!ty) {
				tea::vector<LLVMTypeRef> body;
				for (const auto& el : st->body)
					body.emplace(lowerType(el));

				ty = LLVMStructCreateNamed(C, st->name);
				LLVMStructSetBody(ty, body.data, body.size, st->getSKind() == StructKind::Packed);
			}
			return ty;
		}
		default:
			return nullptr;
		}
	}

	void LLVMLowering::lowerGlobal(const mir::Global* g) {
		LLVMValueRef global;
		std::string linkName = g->linkName ? g->linkName : g->name;
		// :eyes:
		for (size_t p = 0; (p = linkName.find("::", p)) != std::string::npos; p += 1)
			linkName.replace(p, 2, "_");
		LLVMTypeRef gtype = lowerType(((const PointerType*)g->type)->pointee);
		global = LLVMAddGlobal(M, gtype, linkName.c_str());

		if (g->storage == mir::StorageClass::Private)
			LLVMSetLinkage(global, LLVMPrivateLinkage);

		if (g->initializer) {
			LLVMSetInitializer(global, lowerValue(g->initializer));
			if (g->initializer->kind == mir::ValueKind::Constant && g->initializer->subclassData == (uint32_t)mir::ConstantKind::String)
				LLVMSetGlobalConstant(global, true);
		} else
			LLVMSetInitializer(global, LLVMConstNull(gtype));

		if (g->hasattr(mir::GVAttribute::ThreadLocal)) {
			LLVMSetThreadLocal(global, true);
			LLVMSetSection(global, ".tls$BBB");
		}
		
		globalMap[g->name] = global;
	}

	LLVMValueRef LLVMLowering::lowerFunction(const mir::Function* f) {
		LLVMValueRef func;
		if (f->linkName)
			func = LLVMAddFunction(M, f->linkName, lowerType(f->type));
		else {
			std::string linkName = f->name;
			for (size_t p = 0; (p = linkName.find("::", p)) != std::string::npos; p += 1)
				linkName.replace(p, 2, "_");
			func = LLVMAddFunction(M, linkName.c_str(), lowerType(f->type));
		}

		if (f->storage == mir::StorageClass::Private)
			LLVMSetLinkage(func, LLVMPrivateLinkage);

		if (f->cc != mir::CallingConvention::Auto)
			switch (f->cc) {
			case mir::CallingConvention::C: LLVMSetFunctionCallConv(func, LLVMCCallConv); break;
			case mir::CallingConvention::Fast: LLVMSetFunctionCallConv(func, LLVMFastCallConv); break;
			case mir::CallingConvention::Std: LLVMSetFunctionCallConv(func, LLVMX86StdcallCallConv); break;
			default: break;
			}

		uint32_t LLVMNoReturnAttributeKind = LLVMGetEnumAttributeKindForName("noreturn", 9);
		if (f->hasattr(mir::FunctionAttribute::NoReturn))
			LLVMAddAttributeAtIndex(func, LLVMAttributeFunctionIndex, LLVMCreateEnumAttribute(C, LLVMNoReturnAttributeKind, 0));

		globalMap[f->name] = func;
		
		if (f->params.size) {
			for (uint32_t i = 0; i < f->params.size; i++) {
				LLVMValueRef param = LLVMGetParam(func, i);
				valueMap[f->getParam(i)] = param;
				
				if (f->params[i]->name)
					LLVMSetValueName(param, f->getParam(i)->name);
			}
		}

		LLVMBuilderRef builder = LLVMCreateBuilderInContext(C);

		for (const auto& block : f->blocks)
			lowerBasicBlock(block.get()) = LLVMAppendBasicBlockInContext(C, func, block->name);
		
		for (const auto& block : f->blocks) {
			LLVMPositionBuilderAtEnd(builder, lowerBasicBlock(block.get()));
			lowerBlock(block.get(), builder);
		}
		
		LLVMDisposeBuilder(builder);
		blockMap.clear();
		valueMap.clear();
		return func;
	}

	void LLVMLowering::lowerBlock(const mir::BasicBlock* block, LLVMBuilderRef builder) {
		for (const auto& insn : block->body) {
			LLVMValueRef result = nullptr;

			switch (insn.op) {
			case mir::OpCode::Add: {
				LLVMValueRef lhs = lowerValue(insn.operands[0]);
				LLVMValueRef rhs = lowerValue(insn.operands[1]);
				if (insn.result->type->isFloat())
					result = LLVMBuildFAdd(builder, lhs, rhs, insn.result->name);
				else
					result = LLVMBuildAdd(builder, lhs, rhs, insn.result->name);
			} break;

			case mir::OpCode::Sub: {
				LLVMValueRef lhs = lowerValue(insn.operands[0]);
				LLVMValueRef rhs = lowerValue(insn.operands[1]);
				if (insn.result->type->isFloat())
					result = LLVMBuildFSub(builder, lhs, rhs, insn.result->name);
				else
					result = LLVMBuildSub(builder, lhs, rhs, insn.result->name);
			} break;

			case mir::OpCode::Mul: {
				LLVMValueRef lhs = lowerValue(insn.operands[0]);
				LLVMValueRef rhs = lowerValue(insn.operands[1]);
				if (insn.result->type->isFloat())
					result = LLVMBuildFMul(builder, lhs, rhs, insn.result->name);
				else
					result = LLVMBuildMul(builder, lhs, rhs, insn.result->name);
			} break;

			case mir::OpCode::Div: {
				LLVMValueRef lhs = lowerValue(insn.operands[0]);
				LLVMValueRef rhs = lowerValue(insn.operands[1]);
				if (insn.result->type->isFloat())
					result = LLVMBuildFDiv(builder, lhs, rhs, insn.result->name);
				else if (insn.result->type->sign)
					result = LLVMBuildSDiv(builder, lhs, rhs, insn.result->name);
				else
					result = LLVMBuildUDiv(builder, lhs, rhs, insn.result->name);
			} break;

			case mir::OpCode::Mod: {
				LLVMValueRef lhs = lowerValue(insn.operands[0]);
				LLVMValueRef rhs = lowerValue(insn.operands[1]);
				if (insn.result->type->isFloat())
					result = LLVMBuildFRem(builder, lhs, rhs, insn.result->name);
				else if (insn.result->type->sign)
					result = LLVMBuildSRem(builder, lhs, rhs, insn.result->name);
				else
					result = LLVMBuildURem(builder, lhs, rhs, insn.result->name);
			} break;

			case mir::OpCode::Not:
				result = LLVMBuildNot(builder, lowerValue(insn.operands[0]), insn.result->name);
				break;

			case mir::OpCode::And:
				result = LLVMBuildAnd(builder, lowerValue(insn.operands[0]), lowerValue(insn.operands[1]), insn.result->name);
				break;

			case mir::OpCode::Or:
				result = LLVMBuildOr(builder, lowerValue(insn.operands[0]), lowerValue(insn.operands[1]), insn.result->name);
				break;

			case mir::OpCode::Xor:
				result = LLVMBuildXor(builder, lowerValue(insn.operands[0]), lowerValue(insn.operands[1]), insn.result->name);
				break;

			case mir::OpCode::Shl:
				result = LLVMBuildShl(builder, lowerValue(insn.operands[0]), lowerValue(insn.operands[1]), insn.result->name);
				break;

			case mir::OpCode::Shr:
				if (insn.operands[0]->type->sign)
					result = LLVMBuildAShr(builder, lowerValue(insn.operands[0]), lowerValue(insn.operands[1]), insn.result->name);
				else
					result = LLVMBuildLShr(builder, lowerValue(insn.operands[0]), lowerValue(insn.operands[1]), insn.result->name);
				break;

			case mir::OpCode::ICmp:
				result = LLVMBuildICmp(
					builder, icmpPred2llvm[insn.extra],
					lowerValue(insn.operands[0]),
					lowerValue(insn.operands[1]),
					insn.result->name
				);
				break;

			case mir::OpCode::FCmp:
				result = LLVMBuildFCmp(
					builder, fcmpPred2llvm[insn.extra],
					lowerValue(insn.operands[0]),
					lowerValue(insn.operands[1]),
					insn.result->name
				);
				break;

			case mir::OpCode::Load: {
				LLVMValueRef ptr = lowerValue(insn.operands[0]);
				result = LLVMBuildLoad2(builder, lowerType(insn.operands[0]->type->getElementType()), ptr, insn.result->name);
				if (insn.extra & 1) LLVMSetVolatile(result, true);
			} break;

			case mir::OpCode::Store: {
				LLVMValueRef store = LLVMBuildStore(builder, lowerValue(insn.operands[1]), lowerValue(insn.operands[0]));
				if (insn.extra & 1) LLVMSetVolatile(store, true);
			} break;

			case mir::OpCode::Alloca: {
				LLVMBasicBlockRef oldblock = LLVMGetInsertBlock(builder);
				LLVMBasicBlockRef entry = LLVMGetEntryBasicBlock(LLVMGetBasicBlockParent(oldblock));

				LLVMValueRef first = LLVMGetFirstInstruction(entry);
				if (first)
					LLVMPositionBuilderBefore(builder, first);
				else
					LLVMPositionBuilderAtEnd(builder, entry);

				result = LLVMBuildAlloca(builder, lowerType(((const PointerType*)insn.result->type)->pointee), insn.result->name);

				LLVMPositionBuilderAtEnd(builder, oldblock);
				break;
			}

			case mir::OpCode::GetElementPtr: {
				LLVMValueRef ptr = nullptr;
				LLVMTypeRef ptrty = nullptr;
				const mir::Value* base = insn.operands[0];

				// lmk
				if (base->kind == mir::ValueKind::Constant && base->subclassData == (uint32_t)mir::ConstantKind::Array) {
					mir::ConstantArray* arr = (mir::ConstantArray*)base;

					ptrty = lowerType(arr->type);
					ptr = LLVMAddGlobal(M, ptrty, "");
					LLVMSetInitializer(ptr, lowerValue(base));
					LLVMSetGlobalConstant(ptr, true);
					LLVMSetLinkage(ptr, LLVMPrivateLinkage);
				} else {
					ptr = lowerValue(base);
					ptrty = lowerType(base->type->getElementType());
				}

				tea::vector<LLVMValueRef> indices;
				if (base->kind == mir::ValueKind::Constant && base->subclassData == (uint32_t)mir::ConstantKind::Array)
					indices.emplace(LLVMConstInt(LLVMInt32TypeInContext(C), 0, false));
				for (uint32_t i = 1; i < insn.operands.size; i++)
					indices.emplace(lowerValue(insn.operands[i]));

				result = LLVMBuildGEP2(builder, ptrty, ptr, indices.data, indices.size, insn.result->name);
			} break;

			case mir::OpCode::Br:
				LLVMBuildBr(builder, lowerBasicBlock(insn.operands[0]));
				break;

			case mir::OpCode::CondBr:
				LLVMBuildCondBr(
					builder, lowerValue(insn.operands[0]),
					lowerBasicBlock(insn.operands[1]),
					lowerBasicBlock(insn.operands[2])
				);
				break;

			case mir::OpCode::Ret: {
				if (!insn.operands.size)
					LLVMBuildRetVoid(builder);
				else
					LLVMBuildRet(builder, lowerValue(insn.operands[0]));
			} break;

			case mir::OpCode::Phi: {
				tea::vector<LLVMValueRef> incomingValues;
				tea::vector<LLVMBasicBlockRef> incomingBlocks;

				for (uint32_t i = 0; i < insn.operands.size;) {
					incomingValues.emplace(lowerValue(insn.operands[++i]));
					incomingBlocks.emplace(lowerBasicBlock(insn.operands[++i]));
				}

				result = LLVMBuildPhi(builder, lowerType((const Type*)insn.operands[0]), insn.result->name);
				LLVMAddIncoming(
					result,
					incomingValues.data, incomingBlocks.data,
					incomingValues.size
				);
			} break;

			case mir::OpCode::Call: {
				LLVMValueRef callee = lowerValue(insn.operands[0]);
				
				tea::vector<LLVMValueRef> args;
				for (uint32_t i = 1; i < insn.operands.size; i++)
					args.emplace(lowerValue(insn.operands[i]));
				
				FunctionType* ftype = (FunctionType*)insn.operands[0]->type;
				if (insn.result)
					result = LLVMBuildCall2(builder, lowerType(ftype), callee, args.data, args.size, insn.result->name);
				else
					LLVMBuildCall2(builder, lowerType(ftype), callee, args.data, args.size, "");
			} break;

			case mir::OpCode::Nop:
				break;

			case mir::OpCode::Cast: {
				LLVMValueRef value = lowerValue(insn.operands[0]);
				LLVMTypeRef destType = lowerType(insn.result->type);

				const Type* src = insn.operands[0]->type;
				const Type* dst = insn.result->type;

				if (src->isFloat() && dst->isNumeric()) {
					if (dst->sign)
						result = LLVMBuildFPToSI(builder, value, destType, insn.result->name);
					else
						result = LLVMBuildFPToUI(builder, value, destType, insn.result->name);
				} else if (src->isNumeric() && dst->isFloat()) {
					if (src->sign)
						result = LLVMBuildSIToFP(builder, value, destType, insn.result->name);
					else
						result = LLVMBuildUIToFP(builder, value, destType, insn.result->name);
				} else if (src->isNumeric() && dst->isNumeric())
					result = LLVMBuildIntCast2(builder, value, destType, dst->sign, insn.result->name);
				else if ((src->kind == TypeKind::Pointer || src->kind == TypeKind::Function) && dst->isNumeric()) {
					result = LLVMBuildPtrToInt(builder, value, destType, insn.result->name);
				} else if (src->isNumeric() && (dst->kind == TypeKind::Pointer || dst->kind == TypeKind::Function)) {
					result = LLVMBuildIntToPtr(builder, value, destType, insn.result->name);
				} else if (src->isFloat() && dst->isFloat()) {
					result = LLVMBuildFPCast(builder, value, destType, insn.result->name);
				} else
					result = LLVMBuildBitCast(builder, value, destType, insn.result->name);
			} break;

			case mir::OpCode::Unreachable:
				LLVMBuildUnreachable(builder);
				break;

			default:
				ctx.diag.fatal(TEA_NO_SOURCELOC, ErrorCode::InternalError, "cannot lower unknown opcode %d", insn.op);
			}
			
			if (result && insn.result->kind == mir::ValueKind::Instruction)
				valueMap[insn.result.get()] = result;
		}
	}

	LLVMValueRef LLVMLowering::lowerValue(const mir::Value* val) {
		switch (val->kind) {
		case mir::ValueKind::Global: {
			const mir::Global* g = (const mir::Global*)val;
			if (auto* it = globalMap.find(g->name))
				return *it;
			return nullptr;
		}

		case mir::ValueKind::Function: {
			const mir::Function* f = (const mir::Function*)val;
			if (auto* it = globalMap.find(f->name))
				return *it;
			return nullptr;
		}

		case mir::ValueKind::Parameter:
		case mir::ValueKind::Instruction: {
			if (auto* it = valueMap.find(val))
				return *it;
			return nullptr;
		}

		case mir::ValueKind::Constant: {
			switch ((mir::ConstantKind)val->subclassData) {
			case mir::ConstantKind::Number: {
				mir::ConstantNumber* num = (mir::ConstantNumber*)val;
				if (val->type->isNumeric())
					return LLVMConstInt(lowerType(val->type), num->getInteger(), val->type->sign);
				else
					return LLVMConstReal(lowerType(val->type), num->getDouble());
			}

			case mir::ConstantKind::String: {
				mir::ConstantString* str = (mir::ConstantString*)val;
				return LLVMConstStringInContext2(C, str->value.c(), (uint32_t)str->value.length(), false);
			} break;

			case mir::ConstantKind::Array: {
				mir::ConstantArray* arr = (mir::ConstantArray*)val;

				tea::vector<LLVMValueRef> values;
				for (const auto& el : arr->values)
					values.emplace(lowerValue(el));
				return LLVMConstArray(lowerType(arr->type), values.data, values.size);
			} break;

			case mir::ConstantKind::Pointer: {
				mir::ConstantPointer* p = (mir::ConstantPointer*)val;
				return LLVMConstIntToPtr(
					LLVMConstInt(LLVMIntPtrTypeInContext(C, LLVMGetModuleDataLayout(M)), p->value, false),
					lowerType((PointerType*)p->type)
				);
			}

			default:
				return nullptr;
			}
		} break;

		default:
			return LLVMConstNull(LLVMPointerType(LLVMVoidTypeInContext(C), 0));
		}
	}

	static const char* _targetSuffixes[] = {
		"",
		"-unknown-unknown",
		"-unknown-unknown-elf",
		"-unknown-linux-gnu",
		"-unknown-linux-musl",
		"-pc-windows-msvc",
		"-pc-windows-gnu",
		"-apple-darwin",
		"-apple-ios",
		"-none-eabi",
	};

	tea::vector<tea::string> LLVMLowering::supportedTargets() {
		// llvm kinda stupid
		tea::vector<tea::string> valid = { "" };

		for (LLVMTargetRef target = LLVMGetFirstTarget(); target != nullptr; target = LLVMGetNextTarget(target)) {

			tea::string arch = LLVMGetTargetName(target);
			std::replace(arch.c(), arch.c() + arch.length(), '-', '_');

			for (const char* pattern : _targetSuffixes) {
				const std::string& candidate = std::format("{}{}", arch, pattern);

				char* errorMsg = nullptr;
				LLVMTargetRef resolved = nullptr;
				LLVMBool failed = LLVMGetTargetFromTriple(candidate.c_str(), &resolved, &errorMsg);
				if (errorMsg)
					LLVMDisposeMessage(errorMsg);

				if (!failed && resolved == target)
					valid.push(candidate.c_str());
			}
		}

		return valid;
	}

} // namespace tea::backend
