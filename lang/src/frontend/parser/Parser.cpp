#include "frontend/Parser.h"

#include "core/map.h"

namespace tea::frontend {

	static const tea::map<tea::string, AST::GlobalAttribute> name2globalAttr = {
		{"module", AST::GlobalAttribute::Module}
	};

	bool Parser::match(TokenKind kind) {
		if (!is(kind))
			return false;
		lexer.next();
		return true;
	}

	bool Parser::match(KeywordKind kind) {
		if (!is(kind))
			return false;
		lexer.next();
		return true;
	}

	Token Parser::consume(TokenKind kind) {
		if (!is(kind))
			unexpected();
		return lexer.next();
	}

	Token Parser::consume(KeywordKind kind) {
		if (!is(kind))
			unexpected();
		return lexer.next();
	}

	void Parser::unexpected() {
		ctx.diag.fatal({ fsrc, cur().line, cur().column }, ErrorCode::UnexpectedToken, "unexpected token '%s'", cur().text.c());
	}

	AST::Tree Parser::parse() {
		AST::Tree tree;
		while (!is(TokenKind::EndOfFile))
			parseTopLevel(&tree);
		rejectAttrs();
		return tree;
	}

	void Parser::parseTopLevel(AST::Tree* tree) {
		if (match(TokenKind::At)) {
			bool global = match(TokenKind::Not);
			auto attr = parseAttr();
			if (!global)
				pending.emplace(std::move(attr));
			else if (auto it = name2globalAttr.find(attr->name)) {
				attr->extra = (uint32_t)*it;
				tree->emplace(std::move(attr));
			} else
				invalidAttr(attr.get());
			return;
		}

		if (is(KeywordKind::Using)) {
			rejectAttrs();
			parseUsing(tree);
		} else if (is(KeywordKind::Class)) {
			rejectAttrs();
			tree->emplace(parseClass());
		} else if (match(KeywordKind::Import))
			tree->emplace(parseFunction(AST::StorageClass::Public, true));
		else if (is(KeywordKind::Public) || is(KeywordKind::Private)) {
			Token at = lexer.next();
			auto vis = (AST::StorageClass)at.extra;

			if (match(KeywordKind::Import))
				tree->emplace(parseFunction(vis, true));
			else if (is(KeywordKind::Func))
				tree->emplace(parseFunction(vis, false));
			else if (is(KeywordKind::Var)) {
				auto var = parseVariable();
				consume(TokenKind::Semicolon);
				auto global = make<AST::GlobalVariableNode>(at, var->name, var->type, std::move(var->initializer), vis);
				applyAttrs(global.get());
				tree->emplace(std::move(global));
			} else
				unexpected();
		} else
			unexpected();
	}

} // tea::frontend
