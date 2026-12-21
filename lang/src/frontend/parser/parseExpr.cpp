#include "frontend/Parser.h"

#include <filesystem>

#include "core/map.h"

namespace fs = std::filesystem;

namespace tea::frontend {

	static const tea::map<TokenKind, std::pair<int, AST::ExprKind>> binaryOps = {
		{TokenKind::Or, {1, AST::ExprKind::Or}},
		{TokenKind::And, {2, AST::ExprKind::And}},
		{TokenKind::Bor, {3, AST::ExprKind::Bor}},
		{TokenKind::Bxor, {4, AST::ExprKind::Bxor}},
		{TokenKind::Amp, {5, AST::ExprKind::Band}},
		{TokenKind::Eq, {6, AST::ExprKind::Eq}},
		{TokenKind::Neq, {6, AST::ExprKind::Neq}},
		{TokenKind::Lt, {7, AST::ExprKind::Lt}},
		{TokenKind::Le, {7, AST::ExprKind::Le}},
		{TokenKind::Gt, {7, AST::ExprKind::Gt}},
		{TokenKind::Ge, {7, AST::ExprKind::Ge}},
		{TokenKind::Shl, {8, AST::ExprKind::Shl}},
		{TokenKind::Shr, {8, AST::ExprKind::Shr}},
		{TokenKind::Add, {9, AST::ExprKind::Add}},
		{TokenKind::Sub, {9, AST::ExprKind::Sub}},
		{TokenKind::Star, {10, AST::ExprKind::Mul}},
		{TokenKind::Div, {10, AST::ExprKind::Div}},
	};

	std::unique_ptr<AST::ExpressionNode> Parser::parseExpression(bool allowAssignments) {
		return parseRhs(0, parsePrimary(allowAssignments));
	}

	std::unique_ptr<AST::ExpressionNode> Parser::parseRhs(int minPrec, std::unique_ptr<AST::ExpressionNode> lhs) {
		while (true) {
			auto op = binaryOps.find(cur().kind);
			if (!op || op->first < minPrec)
				return lhs;

			Token at = lexer.next();
			auto rhs = parsePrimary();

			auto next = binaryOps.find(cur().kind);
			if (next && next->first > op->first)
				rhs = parseRhs(op->first + 1, std::move(rhs));

			lhs = make<AST::BinaryExprNode>(at, op->second, std::move(lhs), std::move(rhs));
		}
	}

	std::unique_ptr<AST::ExpressionNode> Parser::parsePrimary(bool allowAssignments) {
		Token start = cur();
		auto node = parseAtom();

		while (true) {
			Token at = cur();

			if (match(TokenKind::Lpar))
				node = make<AST::CallNode>(at, std::move(node), parseList(TokenKind::Rpar));
			else if (match(TokenKind::Lbrac)) {
				node = make<AST::BinaryExprNode>(at, AST::ExprKind::Index, std::move(node), parseExpression());
				consume(TokenKind::Rbrac);
			} else if (is(TokenKind::Dot) || is(TokenKind::Arrow)) {
				lexer.next();
				if (at.kind == TokenKind::Arrow)
					node = make<AST::UnaryExprNode>(at, AST::ExprKind::Deref, std::move(node));

				auto key = make<AST::LiteralNode>(at, AST::ExprKind::Identf, consume(TokenKind::Identf).text);
				node = make<AST::BinaryExprNode>(at, AST::ExprKind::FieldIndex, std::move(node), std::move(key));
			} else {
				bool compound = at.kind >= TokenKind::Star && at.kind <= TokenKind::Div && lexer.peek(1).kind == TokenKind::Assign;
				AST::ExprKind kind = node->getEKind();
				bool assignable = kind == AST::ExprKind::Identf || kind == AST::ExprKind::Deref || kind == AST::ExprKind::Index || kind == AST::ExprKind::FieldIndex;
				if (!allowAssignments || !assignable || (!compound && !is(TokenKind::Assign)))
					return node;

				uint32_t extra = compound ? (uint32_t)lexer.next().kind : 0;
				lexer.next();
				node = make<AST::AssignmentNode>(start, std::move(node), parseExpression(), extra);
			}
		}
	}

	#define unary(kind, value) (make<AST::UnaryExprNode>(at, kind, value))
	#define literal(kind) (lexer.next(), make<AST::LiteralNode>(at, kind, at.text))
	std::unique_ptr<AST::ExpressionNode> Parser::parseAtom() {
		Token at = cur();

		switch (at.kind) {
		case TokenKind::Int: return literal(AST::ExprKind::Int);
		case TokenKind::Float: return literal(AST::ExprKind::Float);
		case TokenKind::Double: return literal(AST::ExprKind::Double);
		case TokenKind::String: return literal(AST::ExprKind::String);
		case TokenKind::Char: return literal(AST::ExprKind::Char);

		case TokenKind::Identf: {
			tea::string text = lexer.next().text;
			while (is(TokenKind::Scope)) {
				text += lexer.next().text;
				text += consume(TokenKind::Identf).text;
			}
			return make<AST::LiteralNode>(at, AST::ExprKind::Identf, text);
		}

		case TokenKind::Lpar: {
			lexer.next();
			if (isTypeStart()) {
				Type* type = parseType();
				consume(TokenKind::Rpar);
				auto cast = unary(AST::ExprKind::Cast, parseExpression());
				cast->type = type;
				return cast;
			}
			auto node = parseExpression();
			consume(TokenKind::Rpar);
			return node;
		}

		case TokenKind::Amp:
			lexer.next();
			return unary(AST::ExprKind::Ref, parsePrimary());
		case TokenKind::Star:
			lexer.next();
			return unary(AST::ExprKind::Deref, parseExpression(false));
		case TokenKind::Not:
			lexer.next();
			return unary(AST::ExprKind::Not, parseExpression());

		case TokenKind::Lbrac:
			lexer.next();
			return make<AST::ArrayNode>(at, parseList(TokenKind::Rbrac));

		case TokenKind::At: {
			lexer.next();
			auto attr = parseAttr();
			if (attr->name == "embed")
				return parseEmbed(attr.get());
			invalidAttr(attr.get());
			return make<AST::LiteralNode>(at, AST::ExprKind::String, "");
		}

		default:
			unexpected();
		}
		return nullptr;
	}
	#undef literal
	#undef unary

	std::unique_ptr<AST::ExpressionNode> Parser::parseEmbed(const AST::AttributeNode* attr) {
		if (attr->params.size < 1 || attr->params[0]->getEKind() != AST::ExprKind::String) {
			ctx.diag.error({ fsrc, attr->line, attr->column }, ErrorCode::InvalidTokenTypeAttr, "");
			return std::make_unique<AST::LiteralNode>(AST::ExprKind::String, "", attr->line, attr->column);
		}

		const tea::string& path = ((const AST::LiteralNode*)attr->params[0].get())->value;
		for (const auto& lookup : ctx.importLookup) {
			uint32_t src = ctx.sources.load((fs::path(std::string(lookup)) / path.c()).string().c_str());
			if (!src)
				continue;
			return std::make_unique<AST::LiteralNode>(AST::ExprKind::String, ctx.sources.contentsof(src), attr->line, attr->column);
		}

		ctx.diag.error({ fsrc, attr->line, attr->column }, ErrorCode::InvalidTokenTypeAttr, "failed to o");
		return std::make_unique<AST::LiteralNode>(AST::ExprKind::String, "", attr->line, attr->column);
	}

	tea::vector<std::unique_ptr<AST::ExpressionNode>> Parser::parseList(TokenKind terminator) {
		tea::vector<std::unique_ptr<AST::ExpressionNode>> list;
		if (!match(terminator)) {
			do
				list.emplace(parseExpression());
			while (match(TokenKind::Comma));
			consume(terminator);
		}
		return list;
	}

} // tea::frontend
