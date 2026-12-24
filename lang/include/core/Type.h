#pragma once

#include "core/map.h"
#include "core/umap.h"
#include "core/string.h"
#include "core/vector.h"

#include <memory>

namespace tea {

	enum class TypeKind : uint8_t {
		Void, Bool, Char, Short, Float, Int, Double, Long, String,
		Pointer, Function, Array, Struct
	};

	enum class StructKind : uint8_t {
		None, Packed, Tuple
	};

	struct Type;
	struct ArrayType;
	struct StructType;
	struct PointerType;
	struct FunctionType;

	class TypeTable {
	public:
		tea::vector<std::unique_ptr<Type>> types;
		tea::map<ArrayType, std::unique_ptr<ArrayType>> arrayTypes;
		tea::map<StructType, std::unique_ptr<StructType>> structTypes;
		tea::map<FunctionType, std::unique_ptr<FunctionType>> funcTypes;

		Type* get(const tea::string& name);

		PointerType* Pointer(Type* pointee, bool constant = false);
		ArrayType* Array(Type* elementType, uint32_t size, bool constant = false);
		StructType* Struct(Type** body, uint32_t n, const tea::string& name, StructKind kind);
		FunctionType* Function(Type* returnType, const tea::vector<Type*>& params, bool vararg = false);

		Type* Void(bool constant = false);
		Type* Bool(bool constant = false);
		Type* Float(bool constant = false);
		Type* Double(bool constant = false);
		Type* String(bool constant = false);
		Type* Int(bool constant = false, bool sign = true);
		Type* Long(bool constant = false, bool sign = true);
		Type* Char(bool constant = false, bool sign = true);
		Type* Short(bool constant = false, bool sign = true);

		void renameStruct(StructType* type, const tea::string& newName);

	private:
		Type* primitive(TypeKind kind, bool constant = false, bool sign = true);

		template<typename T, typename... Args>
		T* allocate(Args&&... args) {
			auto ptr = std::make_unique<T>(std::forward<Args>(args)...);
			T* result = ptr.get();
			types.emplace(std::move(ptr));
			return result;
		}
	};

	struct Type {
		TypeKind kind;
		bool constant;
		bool sign;
		uint32_t extra;

		Type(TypeKind kind = TypeKind::Void, bool constant = false, bool sign = true)
			: kind(kind), constant(constant), sign(sign), extra(0) {
		}

		virtual ~Type() = default;

		tea::string str() const;

		bool isFloat() const;
		bool isNumeric() const;
		bool isIndexable() const;

		Type* getElementType() const;
		bool equals(const Type* other) const;
	};

	struct PointerType : Type {
		Type* pointee;

		PointerType(Type* pointee, bool constant = false)
			: Type(TypeKind::Pointer, constant), pointee(pointee) {
		}
	};

	struct FunctionType : Type {
		Type* returnType;
		tea::vector<Type*> params;

		FunctionType(Type* returnType, const tea::vector<Type*>& params, bool vararg = false)
			: Type(TypeKind::Function),
			returnType(returnType),
			params(params) {
			extra = vararg;
		}

		bool operator==(const FunctionType& other) const {
			if (extra != other.extra || !returnType->equals(other.returnType) || params.size != other.params.size)
				return false;

			for (size_t i = 0; i < params.size; i++) {
				if (params[i] != other.params[i])
					return false;
			}

			return true;
		}
	};

	struct ArrayType : Type {
		Type* elementType;

		ArrayType(Type* elementType, uint32_t size, bool constant = false)
			: Type(TypeKind::Array, constant),
			elementType(elementType) {
			extra = size;
		}

		bool operator==(const ArrayType& other) const {
        	return extra == other.extra && constant == other.constant && elementType->equals(other.elementType);
	    }
	};

	struct StructType : Type {
		tea::string name;
		tea::vector<Type*> body;

		StructType(Type** body, uint32_t n, const tea::string& name, StructKind sk)
			: Type(TypeKind::Struct), name(name), body(body, n) {
			extra = (uint32_t)sk;
		}

		StructKind getSKind() const { return (StructKind)extra; }
		void setSKind(StructKind sk) { extra = (uint32_t)sk; }

		bool operator==(const StructType& other) const {
			if (name != other.name || extra != other.extra || body.size != other.body.size)
				return false;

			for (size_t i = 0; i < body.size; i++) {
				if (!body[i]->equals(other.body[i]))
					return false;
			}

			return true;
		}
	};
}

namespace std {
	template<>
	struct hash<tea::FunctionType> {
		size_t operator()(const tea::FunctionType& t) const noexcept {
			size_t h = 1469598103934665603uLL;

			h = (h ^ hash<tea::Type*>{}(t.returnType)) * 1099511628211uLL;

			for (const auto& p : t.params)
				h = (h ^ hash<tea::Type*>{}(p)) * 1099511628211uLL;

			h = (h ^ hash<size_t>{}(t.params.size)) * 1099511628211uLL;
			h = (h ^ hash<bool>{}(t.extra)) * 1099511628211uLL;

			return h;
		}
	};

	template<>
	struct hash<tea::ArrayType> {
		size_t operator()(const tea::ArrayType& t) const noexcept {
			size_t h = 1469598103934665603uLL;

			h = (h ^ hash<tea::Type*>{}(t.elementType)) * 1099511628211uLL;
			h = (h ^ hash<uint32_t>{}(t.extra)) * 1099511628211uLL;

			return h;
		}
	};

	template<>
	struct hash<tea::StructType> {
		size_t operator()(const tea::StructType& t) const noexcept {
			size_t h = 1469598103934665603uLL;

			h = (h ^ hash<tea::string>{}(t.name)) * 1099511628211uLL;

			for (const auto& p : t.body)
				h = (h ^ hash<tea::Type*>{}(p)) * 1099511628211uLL;

			h = (h ^ hash<size_t>{}(t.body.size)) * 1099511628211uLL;
			h = (h ^ hash<tea::StructKind>{}(t.getSKind())) * 1099511628211uLL;

			return h;
		}
	};
}
