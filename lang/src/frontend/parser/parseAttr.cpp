#include "frontend/AST.h"
#include "frontend/Parser.h"

#include "core/map.h"

namespace tea::frontend {

	template<typename E>
	struct AttrDesc {
		E kind;
		std::initializer_list<TypeKind> args;
	};

	template<typename E>
	struct ExprAttrDesc {
		E kind;
		uint32_t ek; // ebk 🏀🐗 // its +1'd if ek==0 then any ek (ebk 🏀🐗)
	};

	static const tea::map<tea::string, AttrDesc<AST::FunctionAttribute>> name2fnAttr = {
		{"link", {AST::FunctionAttribute::Link, {TypeKind::String}}},
		{"inline", {AST::FunctionAttribute::Inline, {}}},
		{"noreturn", {AST::FunctionAttribute::NoReturn, {}}},
		{"cc", {AST::FunctionAttribute::Inline, {TypeKind::String}}}, // type shit
	};

	static const tea::map<tea::string, AttrDesc<AST::GVAttribute>> name2gvAttr = {
		{"volatile", {AST::GVAttribute::Volatile, {}}},
		{"threadlocal", {AST::GVAttribute::ThreadLocal, {}}}
	};

	static const tea::map<tea::string, AttrDesc<AST::VariableAttribute>> name2varAttr = {
		{"volatile", {AST::VariableAttribute::Volatile, {}}},
	};

	static const tea::map<tea::string, ExprAttrDesc<AST::ExprAttribute>> name2exprAttr = {
		{"embed", {AST::ExprAttribute::Embed, (uint32_t)AST::ExprKind::String + 1}},
		{"consteval", {AST::ExprAttribute::Consteval, 0}},
		{"sizeof", {AST::ExprAttribute::Sizeof, 0}},
		{"alignof", {AST::ExprAttribute::Alignof, 0}},
	};

	static const tea::map<tea::string, AST::CallingConvention> name2cc = {
		{"stdcall", AST::CallingConvention::Std},
		{"fastcall", AST::CallingConvention::Fast},
		{"cdecl", AST::CallingConvention::C},
		{"auto", AST::CallingConvention::Auto},
	};

	std::unique_ptr<AST::AttributeNode> Parser::parseAttr() {
		Token name = consume(TokenKind::Identf);
		auto attr = make<AST::AttributeNode>(name, name.text);
		if (match(TokenKind::Lpar))
			attr->params = parseList(TokenKind::Rpar);
		return attr;
	}

	std::unique_ptr<AST::ExpressionNode> Parser::parseExprAttr() {
		Token at = cur();
		const tea::string& name = consume(TokenKind::Identf).text;

		// ##Fuckmacros ##Fuckgnu
		// // must be pibby glitching
		if (name == "currentline") {
			return make<AST::LiteralNode>(at, AST::ExprKind::Int, std::to_string(at.line));
		} else if (name == "currentfile") {
			return make<AST::LiteralNode>(at, AST::ExprKind::String, ctx.sources.pathof(fsrc));
		} else {
			auto it = name2exprAttr.find(name);
			if (!it)
				ctx.diag.fatal({ fsrc, at.line, at.column }, ErrorCode::InvalidTokenTypeAttr, "'%s' is not a valid attribute", name.c());
			
			auto expr = parseExpression();
			if (it->ek != 0 && (AST::ExprKind)(it->ek - 1) != expr->getEKind())
				ctx.diag.fatal({ fsrc, at.line, at.column }, ErrorCode::InvalidTokenTypeAttr, "invalid expression inside attributed expression '%s'", name.c());

			return make<AST::AttrExprNode>(at, it->kind, std::move(expr));
		}
	}

	void Parser::invalidAttr(const AST::AttributeNode* attr) {
		ctx.diag.fatal({ fsrc, attr->line, attr->column }, ErrorCode::InvalidTokenTypeAttr, "'%s' is not a valid attribute", attr->name.c());
	}

	template<typename E>
	static bool validattr(const AST::AttributeNode* attr, const AttrDesc<E>& desc) {
		if (attr->params.size != desc.args.size())
			return false;

		for (size_t i = 0; i < desc.args.size(); i++) {
			if (attr->params[i]->type->kind != desc.args.begin()[i])
				return false;
		}

		return true;
	}

	void Parser::applyAttrs(AST::FunctionNode* node) {
		for (auto& attr : pending) {
			const bool isCC = attr->name == "cc";
			auto it = name2fnAttr.find(attr->name);

			if (!it) {
				invalidAttr(attr.get());
				continue;
			}

			if (!validattr(attr.get(), *it)) {
				ctx.diag.error({ fsrc, attr->line, attr->column }, ErrorCode::InvalidTokenTypeAttr, "invalid arguments for attribute '%s'", attr->name.c());
				continue;
			}

			if (isCC) {
				auto arg = &((const AST::LiteralNode*)attr->params[0].get())->value;
				if (auto cc = name2cc.find(*arg))
					node->cc = *cc;
				else
					ctx.diag.error({ fsrc, attr->line, attr->column }, ErrorCode::InvalidTokenTypeAttr, "invalid calling convention");
			} else {
				node->addattr(it->kind, std::move(attr->params));
			}
		}

		pending.clear();
	}

	void Parser::applyAttrs(AST::GlobalVariableNode* node) {
		for (auto& attr : pending) {
			auto it = name2gvAttr.find(attr->name);
			if (!it) {
				invalidAttr(attr.get());
				continue;
			}

			const auto& desc = *it;
			if (attr->params.size != desc.args.size()) {
				ctx.diag.error({ fsrc, attr->line, attr->column }, ErrorCode::InvalidTokenTypeAttr, "attribute '%s' expects %zu arguments", attr->name.c(), desc.args.size());
				continue;
			}

			bool valid = true;
			for (size_t i = 0; i < desc.args.size(); i++) {
				if (attr->params[i]->type->kind != desc.args.begin()[i]) {
					valid = false;
					break;
				}
			}

			if (!valid) {
				ctx.diag.error({ fsrc, attr->line, attr->column }, ErrorCode::InvalidTokenTypeAttr, "invalid argument type for attribute '%s'", attr->name.c());
				continue;
			}

			node->addattr(desc.kind, std::move(attr->params));
		}
		pending.clear();
	}

	void Parser::applyAttrs(AST::VariableNode* node) {
		for (auto& attr : pending) {
			auto it = name2varAttr.find(attr->name);
			if (!it) {
				invalidAttr(attr.get());
				continue;
			}

			const auto& desc = *it;
			if (attr->params.size != desc.args.size()) {
				ctx.diag.error({ fsrc, attr->line, attr->column }, ErrorCode::InvalidTokenTypeAttr, "attribute '%s' expects %zu arguments", attr->name.c(), desc.args.size());
				continue;
			}

			bool valid = true;
			for (size_t i = 0; i < desc.args.size(); i++) {
				if (attr->params[i]->type->kind != desc.args.begin()[i]) {
					valid = false;
					break;
				}
			}

			if (!valid) {
				ctx.diag.error({ fsrc, attr->line, attr->column }, ErrorCode::InvalidTokenTypeAttr, "invalid argument type for attribute '%s'", attr->name.c());
				continue;
			}

			node->addattr(desc.kind, std::move(attr->params));
		}
		pending.clear();
	}

	void Parser::rejectAttrs() {
		for (const auto& attr : pending)
			invalidAttr(attr.get());
		pending.clear();
	}

} // tea::frontend
