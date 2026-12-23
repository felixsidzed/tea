#include "frontend/Parser.h"

namespace tea::frontend {

	bool Parser::isTypeStart() {
		const tea::string& text = cur().text;
		if (is(KeywordKind::Func))
			return true;
		return is(TokenKind::Identf) && (text == "const" || text == "signed" || text == "unsigned" || ctx.types.get(text));
	}

	Type* Parser::parseType() {
		if (!is(TokenKind::Identf) && !is(TokenKind::Keyword))
			unexpected();
		Token at = lexer.next();
		Type* type = nullptr;

		if (at.text == "func") {
			consume(TokenKind::Lpar);
			Type* returnType = parseType();
			consume(TokenKind::Rpar);
			consume(TokenKind::Lpar);

			bool vararg = false;
			tea::vector<Type*> params;
			if (!match(TokenKind::Rpar)) {
				do {
					if ((vararg = match(TokenKind::Ellipsis)))
						break;
					params.emplace(parseType());
				} while (match(TokenKind::Comma));
				consume(TokenKind::Rpar);
			}

			type = ctx.types.Pointer(ctx.types.Function(returnType, params, vararg));
		} else {
			tea::string name = at.text;
			tea::string last = at.text;
			while (true) {
				if (last == "const" || last == "signed" || last == "unsigned") {
					last = consume(TokenKind::Identf).text;
					name += " ";
					name += last;
				} else if (match(TokenKind::Scope)) {
					name += "::";
					last = consume(TokenKind::Identf).text;
					name += last;
				} else
					break;
			}

			type = ctx.types.get(name);
			if (!type)
				ctx.diag.error({ fsrc, at.line, at.column }, ErrorCode::InvalidTokenTypeAttr, "undefined type '%s'", name.c());
		}

		while (is(TokenKind::Star) && cur().line == at.line) {
			lexer.next();
			bool constant = is(TokenKind::Identf) && cur().text == "const";
			if (constant)
				lexer.next();
			type = ctx.types.Pointer(type, constant);
		}

		// TODO: array size deduction
		while (is(TokenKind::Lbrac) && cur().line == at.line) {
			lexer.next();
			Token size = consume(TokenKind::Int);
			consume(TokenKind::Rbrac);
			type = ctx.types.Array(type, (uint32_t)std::stoul(size.text.c()));
		}

		return type;
	}

} // tea::frontend
