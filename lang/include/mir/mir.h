#pragma once

#include <memory>

#include "mir/Scope.h"
#include "core/context.h"
#include "frontend/AST.h"

namespace tea::mir {

	using GVAttribute = frontend::AST::GVAttribute;
	using StorageClass = frontend::AST::StorageClass;
	using CallingConvention = frontend::AST::CallingConvention;
	using FunctionAttribute = frontend::AST::FunctionAttribute;
	using VariableAttribute = frontend::AST::VariableAttribute;

	enum class OpCode {
		// Arithmetic operations
		Add, Sub, Mul, Div, Mod,

		// Bitwise operations
		Not, And, Or, Xor, Shl, Shr,

		// Comparison
		ICmp, FCmp,

		// Memory
		Load, Store, Alloca, GetElementPtr,

		// Control flow
		Br, CondBr, Ret, Phi,

		// Functions
		Call, GetVarArg,

		// Miscellaneous
		Nop, Cast, Unreachable
	};

	enum class FCmpPredicate : uint32_t { OEQ, ONEQ, OGT, OGE, OLT, OLE, TRUE, FALSE };
	enum class ICmpPredicate : uint32_t { EQ, NEQ, SGT, UGT, SGE, UGE, SLT, ULT, SLE, ULE };

	enum class ValueKind {
		Function,
		Parameter,
		Constant,
		Global,
		Instruction,

		Null
	};

	enum class ConstantKind {
		Number,
		String,
		Array,
		Pointer
	};

	class Value {
	public:
		uint32_t subclassData = 0; // super necessary
		ValueKind kind;

		tea::Type* type;
		const char* name;

		Value(ValueKind kind, tea::Type* type) : kind(kind), type(type), name(nullptr) {
		}

		virtual ~Value() = default;
	};

	typedef tea::vector<mir::Value*> ValueList;

	struct Instruction {
		OpCode op;
		uint32_t extra;
		tea::vector<Value*> operands;
		std::unique_ptr<Value> result;

		Instruction()
			: op(OpCode::Nop), extra(0), result(nullptr) {
		}
	};

	class Module;
	class Function;

	class BasicBlock {
	public:
		Scope scope;
		tea::vector<Instruction> body;

		Function* parent = nullptr;
		const char* name = nullptr;

		BasicBlock(const char* name, Function* parent)
			: parent(parent), name(name) {
		}

		const Instruction* getTerminator() const {
			if (body.empty())
				return nullptr;

			const Instruction* insn = body.end() - 1;
			switch (insn->op) {
			case OpCode::Br:
			case OpCode::Ret:
			case OpCode::CondBr:
			case OpCode::Unreachable:
				return insn;
			default:
				return nullptr;
			}
		}
	};

	class ConstantNumber : public Value {
		union {
			double f;
			uint64_t i;
		} value;

	public:
		ConstantNumber(tea::Type* type, uint64_t i) : Value(ValueKind::Constant, type), value{ .i = i } {
			subclassData = (uint32_t)ConstantKind::Number;
		};

		ConstantNumber(tea::Type* type, double f) : Value(ValueKind::Constant, type), value{ .f = f } {
			subclassData = (uint32_t)ConstantKind::Number;
		};

		uint8_t getBitwidth() const {
			switch (type->kind) {
			case TypeKind::Bool:
				return 1;
			case TypeKind::Char:
				return 8;
			case TypeKind::Short:
				return 16;
			case TypeKind::Float:
			case TypeKind::Int:
				return 32;
			case TypeKind::Double:
			case TypeKind::Long:
				return 64;
			default:
				return 0;
			}
		}

		double getDouble() const { return value.f; }
		uint64_t getInteger() const { return value.i; }

		int64_t getSInteger() const {
			uint8_t bits = getBitwidth();
			uint64_t val = value.i;
			if (bits < 64) {
				if (val & (1ull << (bits - 1)))
					val |= (~0ull << bits);
				else
					val &= ((1ull << bits) - 1);
			}
			return (int64_t)val;
		}
	};

	class ConstantString : public Value {
	public:
		tea::string value;

		ConstantString(tea::Context& ctx, const tea::string& value)
			: Value(ValueKind::Constant, ctx.types.Array(ctx.types.Char(true), (uint32_t)value.length() + 1, true)), value(value) {
			subclassData = (uint32_t)ConstantKind::String;
		}
	};

	class ConstantArray : public Value {
	public:
		tea::vector<Value*> values;

		ConstantArray(tea::Context& ctx, Type* elementType, Value** values, uint32_t n)
			: Value(ValueKind::Constant, ctx.types.Array(elementType, n, true)), values(values, n) {
			subclassData = (uint32_t)ConstantKind::Array;
		}
	};

	class ConstantPointer : public Value {
	public:
		uintptr_t value;

		ConstantPointer(tea::Context& ctx, tea::Type* pointee, uintptr_t value)
			: Value(ValueKind::Constant, ctx.types.Pointer(pointee, false)), value(value) {
			subclassData = (uint32_t)ConstantKind::Pointer;
		}
	};

	class Function : public Value {
	public:
		Scope scope;
		tea::vector<std::unique_ptr<Value>> params;
		tea::vector<std::unique_ptr<BasicBlock>> blocks;

		StorageClass storage;
		CallingConvention cc;
		Module* parent = nullptr;
		const char* linkName = nullptr;

		Function(StorageClass storage, tea::FunctionType* type, Module* parent)
			: Value(ValueKind::Function, type), storage(storage), cc(CallingConvention::Auto), parent(parent) {
		};

		void clearattrs() { subclassData = 0; };
		void addattr(FunctionAttribute attr) { subclassData |= (uint32_t)attr; };
		bool hasattr(FunctionAttribute attr) const { return subclassData & (uint32_t)attr; };
		void removeattr(FunctionAttribute attr) { subclassData &= ~(uint32_t)attr; };

		BasicBlock* appendBlock(const tea::string& name);

		Value* getParam(uint32_t i) const { return params[i].get(); }
		BasicBlock* getBlock(uint32_t i) const { return blocks[i].get(); }
	};

	class Global : public Value {
	public:
		Value* initializer = nullptr;
		const char* linkName = nullptr;
		StorageClass storage = StorageClass::Public;

		Global(Type* type, StorageClass storage, Value* initializer = nullptr) :
			Value(ValueKind::Global, type), initializer(initializer), storage(storage) {
		}

		void clearattrs() { subclassData = 0; };
		void addattr(GVAttribute attr) { subclassData |= (uint32_t)attr; };
		bool hasattr(GVAttribute attr) const { return subclassData & (uint32_t)attr; };
		void removeattr(GVAttribute attr) { subclassData &= ~(uint32_t)attr; };
	};

	struct DataLayout {
		// std::endian
		uint8_t endian = (uint8_t)std::endian::native;
		uint8_t maxNativeBytes = sizeof(void*);
	};

	class Module {
	public:
		Scope scope;
		tea::Context& ctx;
		tea::vector<std::unique_ptr<Value>> body;

		DataLayout dl;
		tea::string source;
		tea::string target;

		class ConstantArrayKey {
		public:
			Type* elementType;
			tea::vector<Value*> values; // TODO: ughhhh

			bool operator==(const ConstantArrayKey& other) const {
				if (elementType != other.elementType) return false;
				if (values.size != other.values.size) return false;
				for (uint32_t i = 0; i < values.size; i++)
					if (values[i] != other.values[i]) return false;
				return true;
			};
		};

		tea::map<ConstantArrayKey, std::unique_ptr<ConstantArray>> arrConst;
		tea::map<tea::string, std::unique_ptr<ConstantString>> strConst;

		tea::umap<uint8_t, std::unique_ptr<ConstantNumber>> num0Const;
		tea::umap<uint8_t, std::unique_ptr<ConstantNumber>> num1Const;
		tea::umap<uint64_t, std::unique_ptr<ConstantNumber>> numConst;

		tea::map<size_t, std::unique_ptr<ConstantPointer>> ptrConst;

		Module(tea::Context& ctx, const tea::string& source) : ctx(ctx), source(source) {
		}

		uint32_t getSize(const tea::Type* type) const;
		uint32_t getAlignment(const tea::Type* type) const;
		Global* getNamedGlobal(const tea::string& name) const;
		Function* getNamedFunction(const tea::string& name) const;
		Function* addFunction(const tea::string& name, tea::FunctionType* ftype);
		Global* addGlobal(const tea::string& name, Type* type, Value* initializer);

		ConstantString* conststr(const tea::string& value);
		ConstantPointer* constptr(Type* pointee, uintptr_t value);
		ConstantArray* constarr(Type* elementType, Value** values, uint32_t n);
		template<typename T,typename=typename std::enable_if<std::is_same<T,double>::value>::type>
		ConstantNumber* constnum(double value, uint8_t bitwidth, bool sign = true);
		ConstantNumber* constnum(uint64_t value, uint8_t bitwidth, bool sign = true);
	};

	class Builder {
	public:
		tea::Context& ctx;
		BasicBlock* block = nullptr;

		Builder(tea::Context& ctx) : ctx(ctx) {};

		Instruction* unreachable();
		Instruction* ret(Value* val);
		Value* globalString(const tea::string& str);
		Value* alloca_(Type* type, const char* name);
		Value* gep(Value* ptr, Value* idx, const char* name);
		Value* call(Value* func, Value* arg, const char* name);
		Instruction* br(BasicBlock* block, bool change = true);
		Value* cast(Value* val, Type* targetType, const char* name);
		Value* getVarArg(Type* type, Value* index, const char* name);
		Value* load(Value* ptr, const char* name, bool volat = false);
		Instruction* store(Value* ptr, Value* val, bool volat = false);
		Value* binop(OpCode op, Value* lhs, Value* rhs, const char* name);
		Value* arithm(OpCode op, Value* lhs, Value* rhs, const char* name);
		Instruction* cbr(Value* pred, BasicBlock* truthy, BasicBlock* falsy);
		Value* call(Value* func, Value** args, uint32_t n, const char* name);
		Value* gep(Value* ptr, Value** indicies, uint32_t n, const char* name);
		Value* icmp(ICmpPredicate pred, Value* lhs, Value* rhs, const char* name);
		Value* fcmp(FCmpPredicate pred, Value* lhs, Value* rhs, const char* name);
	private:
		Value* implicit(Type* expected, Value* got);
	};

} // namespace tea::mir

namespace std {
	template<>
	struct hash<tea::mir::Module::ConstantArrayKey> {
		size_t operator()(const tea::mir::Module::ConstantArrayKey& key) const noexcept {
			size_t h = std::hash<tea::Type*>{}(key.elementType);
			for (tea::mir::Value* val : key.values)
				h ^= std::hash<tea::mir::Value*>{}(val) + 0x9e3779b9 + (h << 6) + (h >> 2);
			return h;
		}
	};
}
