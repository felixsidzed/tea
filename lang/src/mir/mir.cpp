#include "mir/mir.h"

#include "core/Type.h"
#include "frontend/AST.h"

namespace tea::mir {

	using StorageClass = frontend::AST::StorageClass;

	Function* Module::addFunction(const tea::string& name, tea::FunctionType* ftype) {
		Function* f = (Function*)body.emplace(std::make_unique<Function>(StorageClass::Public, ftype, this))->get();
		f->name = scope.add(name);

		for (tea::Type* paramType : ftype->params) {
			auto param = std::make_unique<Value>(ValueKind::Parameter, paramType);
			param->name = f->scope.add("");
			f->params.emplace(std::move(param));
		}

		return f;
	}

	Global* Module::addGlobal(const tea::string& name, Type* type, Value* initializer) {
		Global* g = (Global*)body.emplace_front(std::make_unique<Global>(ctx.types.Pointer(type), StorageClass::Public, initializer))->get();
		g->name = scope.add(name);
		return g;
	}

	uint32_t Module::getSize(const tea::Type* type) const {
		switch (type->kind) {
		case TypeKind::Char:
		case TypeKind::Bool:
			return 1;

		case TypeKind::Short:
			return 2;

		case TypeKind::Int:
		case TypeKind::Float:
			return 4;

		case TypeKind::Long:
		case TypeKind::Double:
			return 8;

		case TypeKind::Pointer:
		case TypeKind::String:
		case TypeKind::Function:
			return dl.maxNativeBytes;

		case TypeKind::Array: {
			ArrayType* arr = (ArrayType*)type;
			return getSize(arr->elementType) * arr->extra;
		}

		case TypeKind::Struct: {
			StructType* st = (StructType*)type;
			if (!st->body.size)
				return 1;

			uint32_t size = 0;
			uint32_t alignment = 0;

			if (st->getSKind() == StructKind::Packed) {
				for (const auto& el : st->body) {
					uint32_t elsz = getSize(el);
					if (elsz > alignment)
						alignment = elsz - 1;
				}
			}
		
			for (const auto& el : st->body)
				size += getSize(el);
			
			return (size + alignment) & ~alignment;
		}

		default:
			return 0;
		}
	}

	uint32_t Module::getAlignment(const tea::Type* type) const {
		switch (type->kind) {
		case TypeKind::Char:
		case TypeKind::Bool:
		case TypeKind::Short:
		case TypeKind::Int:
		case TypeKind::Float:
		case TypeKind::Long:
		case TypeKind::Double:
		case TypeKind::Pointer:
		case TypeKind::String:
		case TypeKind::Function:
			return getSize(type);

		
		case TypeKind::Array: {
			return getAlignment(((ArrayType*)type)->elementType);
		}

		case TypeKind::Struct: {
			StructType* st = (StructType*)type;
			if (st->body.empty() || st->getSKind() == StructKind::Packed)
				return 1;

			uint32_t alignment = 1;
			for (const auto& el : st->body) {
				uint32_t elal = getAlignment(el);
				if (elal > alignment)
					alignment = elal;
			}

			return alignment;
		}

		default:
			return 1;
		}
	}

	Global* Module::getNamedGlobal(const tea::string& name) const {
		for (const auto& el : body)
			if (el->kind == ValueKind::Global && el->name == name)
				return (Global*)el.get();
		return nullptr;
	}

	Function* Module::getNamedFunction(const tea::string& name) const {
		for (const auto& el : body)
			if (el->kind == ValueKind::Function && el->name == name)
				return (Function*)el.get();
		return nullptr;
	}

	BasicBlock* Function::appendBlock(const tea::string& name) {
		return blocks.emplace(std::make_unique<BasicBlock>(scope.add(name), this))->get();
	}

} // namespace tea::mir
