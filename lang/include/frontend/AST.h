#pragma once

#include <memory>

#include "core/Type.h"
#include "core/string.h"
#include "core/vector.h"

// TODO: move to arena alloc
namespace tea::frontend::AST {
	enum class NodeKind: uint32_t {
		Function, Return,
		Expression, Call,
		FunctionImport,
		Variable, GlobalVariable,
		If, Else, ElseIf,
		WhileLoop, ForLoop, LoopInterrupt,
		Class, Attribute
	};

	enum class ExprKind : uint32_t {
		String, Char, Int, Float, Double,
		Identf, Call,
		Add, Sub, Mul, Div,
		Eq, Neq, Lt, Gt, Le, Ge,
		Not, And, Or,
		Ref, Deref, Cast,
		Array, Index, FieldIndex,
		Band, Bor, Bxor, Shr, Shl,
		Assignment
	};

	enum class StorageClass : uint8_t {
		Public, Private
	};

	enum class CallingConvention : uint8_t {
		Std, Fast, C, Auto
	};

	enum class FunctionAttribute : uint32_t {
		Inline = 1 << 0,
		NoReturn = 1 << 1,
		Link = 1 << 2,

		_count = 3
	};

	enum class GVAttribute : uint32_t {
		ThreadLocal = 1 << 0
	};

	enum class GlobalAttribute : uint32_t {
		Module = 1 << 0
	};

	struct Node {
		NodeKind kind;
		uint32_t extra;
		uint32_t line, column;

		explicit Node(NodeKind kind, uint32_t line, uint32_t column, uint32_t extra = 0)
			: kind(kind), extra(extra), line(line), column(column) {
		}
		virtual ~Node() = default;
	};

	typedef tea::vector<std::unique_ptr<Node>> Tree;

	struct ExpressionNode : Node {
		static constexpr NodeKind NODE_KIND = NodeKind::Expression;

		Type* type;

		ExpressionNode(ExprKind ekind, uint32_t line, uint32_t column)
			: Node(NODE_KIND, line, column, (uint32_t)ekind), type(nullptr) {
		}

		ExprKind getEKind() const { return (ExprKind)extra; }
		void setEKind(ExprKind ekind) { extra = (uint32_t)ekind; }
	};

	struct LiteralNode : ExpressionNode {
		tea::string value;

		LiteralNode(ExprKind ekind, const tea::string& val, uint32_t line, uint32_t column)
			: ExpressionNode(ekind, line, column), value(val) {
		}
	};

	struct BinaryExprNode : ExpressionNode {
		std::unique_ptr<ExpressionNode> lhs;
		std::unique_ptr<ExpressionNode> rhs;

		BinaryExprNode(
			ExprKind ekind,
			std::unique_ptr<ExpressionNode> lhs,
			std::unique_ptr<ExpressionNode> rhs,
			uint32_t line, uint32_t column
		) : ExpressionNode(ekind, line, column), lhs(std::move(lhs)), rhs(std::move(rhs)) {
		}
	};

	// blame hypergamy
	typedef tea::vector<std::unique_ptr<ExpressionNode>> ExpressionList;

	struct AttributeNode : Node {
		static constexpr NodeKind NODE_KIND = NodeKind::Attribute;

		ExpressionList params;

		AttributeNode(
			uint32_t line, uint32_t column
		) : Node(NODE_KIND, line, column) {}
	};

	struct FunctionNode : Node {
		static constexpr NodeKind NODE_KIND = NodeKind::Function;

		CallingConvention cc;
		StorageClass vis;
		bool vararg;
		tea::string name;
		Type* returnType;
		tea::vector<std::pair<Type*, tea::string>> params;
		tea::umap<FunctionAttribute, ExpressionList> attrParams;
		tea::vector<std::unique_ptr<struct VariableNode>> variables;

		Tree body;

		FunctionNode(
			StorageClass vis,
			CallingConvention cc,
			const tea::string& name,
			const tea::vector<std::pair<Type*, tea::string>>& params,
			Type* retType, bool vararg,
			uint32_t line, uint32_t column
		)
			: Node(NODE_KIND, line, column),
			cc(cc), vis(vis), vararg(vararg), name(name), returnType(retType), params(params) {
		}

		void clearAttributes() { extra = 0; };
		void addAttribute(FunctionAttribute attr) { extra |= (uint32_t)attr; };
		bool hasAttribute(FunctionAttribute attr) const { return extra & (uint32_t)attr; };
		void removeAttribute(FunctionAttribute attr) { extra &= ~(uint32_t)attr; };

		void addAttribute(FunctionAttribute attr, ExpressionList&& params) {
			extra |= (uint32_t)attr;
			if (!params.empty())
				attrParams[attr] = std::move(params);
		};
		const ExpressionList* getAttrParams(FunctionAttribute attr) const { return attrParams.find(attr); }
	};

	struct ReturnNode : Node {
		static constexpr NodeKind NODE_KIND = NodeKind::Return;
		
		std::unique_ptr<ExpressionNode> value;

		ReturnNode(std::unique_ptr<ExpressionNode> value, uint32_t line, uint32_t column)
			: Node(NODE_KIND, line, column), value(std::move(value)) {
		}
	};

	struct CallNode : ExpressionNode {
		std::unique_ptr<ExpressionNode> callee;
		ExpressionList args;

		CallNode(
			std::unique_ptr<ExpressionNode> callee,
			ExpressionList&& args,
			uint32_t _line, uint32_t _column
		) : ExpressionNode(ExprKind::Call, _line, _column), callee(std::move(callee)), args(std::move(args)) {}
	};

	struct FunctionImportNode : Node {
		static constexpr NodeKind NODE_KIND = NodeKind::FunctionImport;
		
		CallingConvention cc;
		bool vararg;
		tea::string name;
		Type* returnType;
		tea::vector<std::pair<Type*, tea::string>> params;
		tea::umap<FunctionAttribute, ExpressionList> attrParams;

		FunctionImportNode(
			CallingConvention cc,
			const tea::string& name,
			const tea::vector<std::pair<Type*, tea::string>>& params,
			Type* retType, bool vararg,
			uint32_t line, uint32_t column
		)
			: Node(NODE_KIND, line, column),
			cc(cc), vararg(vararg), name(name), returnType(retType), params(params) {
		}

		void clearAttributes() { extra = 0; };
		void addAttribute(FunctionAttribute attr) { extra |= (uint32_t)attr; };
		bool hasAttribute(FunctionAttribute attr) const { return extra & (uint32_t)attr; };
		void removeAttribute(FunctionAttribute attr) { extra &= ~(uint32_t)attr; };

		void addAttribute(FunctionAttribute attr, ExpressionList&& params) {
			extra |= (uint32_t)attr;
			if (!params.empty())
				attrParams[attr] = std::move(params);
		};
		const ExpressionList* getAttrParams(FunctionAttribute attr) const { return attrParams.find(attr); }
	};

	struct VariableNode : Node {
		static constexpr NodeKind NODE_KIND = NodeKind::Variable;
		
		tea::string name;
		Type* type;
		std::unique_ptr<ExpressionNode> initializer;

		VariableNode(
			const tea::string& name,
			Type* type,
			std::unique_ptr<ExpressionNode> initializer,
			uint32_t line, uint32_t column
		)
			: Node(NODE_KIND, line, column), name(name), type(type), initializer(std::move(initializer)) {
		}
	};

	struct ElseNode : Node {
		static constexpr NodeKind NODE_KIND = NodeKind::Else;
		
		Tree body;

		ElseNode(uint32_t line, uint32_t column)
			: Node(NODE_KIND, line, column) {
		}
	};

	struct ElseIfNode : Node {
		static constexpr NodeKind NODE_KIND = NodeKind::ElseIf;
		
		std::unique_ptr<ExpressionNode> pred;
		std::unique_ptr<struct ElseIfNode> next;

		Tree body;

		ElseIfNode(
			std::unique_ptr<ExpressionNode> pred,
			std::unique_ptr<struct ElseIfNode> next,
			uint32_t line, uint32_t column
		) : Node(NODE_KIND, line, column),
			pred(std::move(pred)), next(std::move(next)) {
		}
	};

	struct IfNode : Node {
		static constexpr NodeKind NODE_KIND = NodeKind::If;
		
		std::unique_ptr<ExpressionNode> pred;
		std::unique_ptr<ElseNode> otherwise;
		std::unique_ptr<ElseIfNode> elseIf;

		Tree body;

		IfNode(
			std::unique_ptr<ExpressionNode> pred,
			uint32_t line, uint32_t column
		) : Node(NODE_KIND, line, column), pred(std::move(pred)) {
		}
	};

	struct GlobalVariableNode : Node {
		static constexpr NodeKind NODE_KIND = NodeKind::GlobalVariable;
		
		tea::string name;
		Type* type;
		StorageClass vis;
		std::unique_ptr<ExpressionNode> initializer;
		tea::umap<GVAttribute, ExpressionList> attrParams;

		GlobalVariableNode(
			const tea::string& name,
			Type* type,
			std::unique_ptr<ExpressionNode> initializer,
			StorageClass vis,
			uint32_t line, uint32_t column
		)
			: Node(NODE_KIND, line, column),
			name(name), type(type), vis(vis), initializer(std::move(initializer)) {
		}

		void clearAttributes() { extra = 0; };
		void addAttribute(GVAttribute attr) { extra |= (uint32_t)attr; };
		bool hasAttribute(GVAttribute attr) const { return extra & (uint32_t)attr; };
		void removeAttribute(GVAttribute attr) { extra &= ~(uint32_t)attr; };

		void addAttribute(GVAttribute attr, ExpressionList&& params) {
			extra |= (uint32_t)attr;
			if (!params.empty())
				attrParams[attr] = std::move(params);
		};
		const ExpressionList* getAttrParams(GVAttribute attr) const { return attrParams.find(attr); }
	};

	struct UnaryExprNode : ExpressionNode {
		std::unique_ptr<ExpressionNode> value;

		UnaryExprNode(
			ExprKind ekind,
			std::unique_ptr<ExpressionNode> value,
			uint32_t line, uint32_t column
		) : ExpressionNode(ekind, line, column), value(std::move(value)) {
		}
	};

	struct WhileLoopNode : Node {
		static constexpr NodeKind NODE_KIND = NodeKind::WhileLoop;
		
		std::unique_ptr<ExpressionNode> pred;

		Tree body;

		WhileLoopNode(
			std::unique_ptr<ExpressionNode> pred,
			uint32_t line, uint32_t column
		) : Node(NODE_KIND, line, column), pred(std::move(pred)) {
		}
	};

	struct AssignmentNode : ExpressionNode {
		std::unique_ptr<ExpressionNode> lhs;
		std::unique_ptr<ExpressionNode> rhs;
		uint32_t extraOp;

		AssignmentNode(
			std::unique_ptr<ExpressionNode> lhs,
			std::unique_ptr<ExpressionNode> rhs,
			uint32_t extraOp,
			uint32_t line, uint32_t column
		) : ExpressionNode(ExprKind::Assignment, line, column), lhs(std::move(lhs)), rhs(std::move(rhs)), extraOp(extraOp) {
		}
	};

	struct ArrayNode : ExpressionNode {
		ExpressionList values;

		ArrayNode(
			ExpressionList&& values,
			uint32_t line, uint32_t column
		) : ExpressionNode(ExprKind::Array, line, column), values(std::move(values)) {
		}
	};

	struct ForLoopNode : Node {
		static constexpr NodeKind NODE_KIND = NodeKind::ForLoop;
		
		std::unique_ptr<VariableNode> var;
		std::unique_ptr<ExpressionNode> pred;
		std::unique_ptr<ExpressionNode> step;
		
		Tree body;

		ForLoopNode(
			std::unique_ptr<VariableNode> var,
			std::unique_ptr<ExpressionNode> pred,
			std::unique_ptr<ExpressionNode> step,
			uint32_t line, uint32_t column
		) : Node(NODE_KIND, line, column), var(std::move(var)), pred(std::move(pred)), step(std::move(step)) {
		}
	};

	struct ClassNode : Node {
		static constexpr NodeKind NODE_KIND = NodeKind::Class;
		
		StructType* type;
		tea::vector<std::unique_ptr<Node>> members;

		ClassNode(
			StructType* type,
			tea::vector<std::unique_ptr<Node>>&& members,
			uint32_t line, uint32_t column
		) : Node(NODE_KIND, line, column), type(type), members(std::move(members)) {
		}
	};

	template<typename T>
	inline T* nodecast(AST::Node* node) { return node->kind == T::NODE_KIND ? (T*)node : nullptr; }
	template<typename T>
	inline T* nodecast(const std::unique_ptr<AST::Node>& node) { return nodecast<T>(node.get()); }
}
