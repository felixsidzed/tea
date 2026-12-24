#include "frontend/AST.h"
#include "frontend/Lexer.h"
#include "frontend/Parser.h"

namespace tea::frontend {

	KeywordKind Parser::parseBlock(AST::Tree* body, bool branches) {
		while (true) {
			if (match(KeywordKind::End))
				return KeywordKind::End;
			if (branches && match(KeywordKind::Else))
				return KeywordKind::Else;
			if (branches && match(KeywordKind::ElseIf))
				return KeywordKind::ElseIf;

			if (is(TokenKind::EndOfFile))
				ctx.diag.fatal({ fsrc, cur().line, cur().column }, ErrorCode::UnexpectedToken, "unexpected EOF (did you forget to close a block?)");

			if (auto node = parseStat())
				body->emplace(std::move(node));
		}
	}

	std::unique_ptr<AST::Node> Parser::parseStat() {
		if (match(TokenKind::Semicolon))
			return nullptr;

		if (is(TokenKind::At)) {
			// TODO: lmk (2)
			const auto& takeanap = lexer.peek(1);
			if (takeanap.kind == TokenKind::Identf) {
				const auto& letyouknowwhatdude = takeanap.text;
				if (letyouknowwhatdude == "volatile") { // lmk // smh
					consume(TokenKind::At);
					pending.emplace(parseAttr());
				}
			}
		}

		if (!is(TokenKind::Keyword)) {
			auto expr = parseExpression();
			consume(TokenKind::Semicolon);
			return expr;
		}

		switch ((KeywordKind)cur().extra) {
		case KeywordKind::Var: {
			auto node = parseVariable();
			applyAttrs(node.get());
			consume(TokenKind::Semicolon);
			return std::move(node);
		}

		case KeywordKind::Return: {
			rejectAttrs();
			Token at = lexer.next();
			auto node = make<AST::ReturnNode>(at, parseExpression());
			consume(TokenKind::Semicolon);
			return node;
		}

		case KeywordKind::Break:
		case KeywordKind::Continue: {
			rejectAttrs();
			Token at = lexer.next();
			consume(TokenKind::Semicolon);
			return std::make_unique<AST::Node>(AST::NodeKind::LoopInterrupt, at.line, at.column, at.extra == (uint32_t)KeywordKind::Continue);
		}

		case KeywordKind::If:
			rejectAttrs();
			return parseIf();

		case KeywordKind::While: {
			rejectAttrs();
			Token at = lexer.next();
			auto node = make<AST::WhileLoopNode>(at, parseCondition());
			parseBlock(&node->body);
			return node;
		}

		case KeywordKind::For:
			rejectAttrs();
			return parseFor();

		case KeywordKind::Do: {
			rejectAttrs();
			Token at = lexer.next();
			auto node = make<AST::BlockNode>(at);
			parseBlock(&node->body);
			return node;
		}

		default:
			unexpected();
			TEA_UNREACHABLE();
		}
		return nullptr;
	}

	std::unique_ptr<AST::ExpressionNode> Parser::parseCondition() {
		consume(TokenKind::Lpar);
		auto pred = parseExpression();
		consume(TokenKind::Rpar);
		consume(KeywordKind::Do);
		return pred;
	}

	std::unique_ptr<AST::IfNode> Parser::parseIf() {
		Token at = lexer.next();
		auto node = make<AST::IfNode>(at, parseCondition());
		KeywordKind terminator = parseBlock(&node->body, true);

		auto link = &node->elseIf;
		while (terminator == KeywordKind::ElseIf) {
			Token elseIfAt = cur();
			*link = make<AST::ElseIfNode>(elseIfAt, parseCondition(), nullptr);
			terminator = parseBlock(&link->get()->body, true);
			link = &(*link)->next;
		}

		if (terminator == KeywordKind::Else) {
			node->otherwise = make<AST::ElseNode>(at);
			parseBlock(&node->otherwise->body);
		}

		return node;
	}

	std::unique_ptr<AST::ForLoopNode> Parser::parseFor() {
		Token at = lexer.next();
		std::unique_ptr<AST::VariableNode> var;
		std::unique_ptr<AST::ExpressionNode> pred, step;

		consume(TokenKind::Lpar);
		if (!match(TokenKind::Semicolon)) {
			var = parseVariable();
			consume(TokenKind::Semicolon);
		}
		if (!match(TokenKind::Semicolon)) {
			pred = parseExpression();
			consume(TokenKind::Semicolon);
		}
		if (!is(TokenKind::Rpar))
			step = parseExpression();
		consume(TokenKind::Rpar);
		consume(KeywordKind::Do);

		auto node = make<AST::ForLoopNode>(at, std::move(var), std::move(pred), std::move(step));
		parseBlock(&node->body);
		return node;
	}

} // tea::frontend
