#pragma once

#include "core/string.h"
#include "core/vector.h"
#include "core/context.h"

namespace tea::frontend {
	enum class TokenKind {
		// Literals
		String, Int, Float, Double, Char,

		// Identifiers
		Identf, Keyword,

		// Parentheses
		Lpar, Rpar, Lbrac, Rbrac,

		// Punctuation
		Semicolon, Comma, Colon, Dot, Ellipsis,

		// Symbols
		Scope, At, Assign, Arrow, Tilde, Amp,

		// Arithmetical Operators
		Star, Sub, Add, Div,

		// Logical Operators
		Not, And, Or,

		// Comparison Operators
		Eq, Neq, Lt, Gt, Le, Ge,

		// Bitwise Operators
		Bor, Bxor, Shr, Shl,

		// EOF
		EndOfFile
	};

	enum class KeywordKind : uint32_t {
		Public, Private, Import,
		//Macro,
		If, Else, ElseIf, Do, While, For, Break, Continue,
		Func, Return, End, Var,
		Class//, New
	};
	
	struct Token {
		TokenKind kind = TokenKind::EndOfFile;
		uint32_t extra = 0;

		tea::string text;

		uint32_t line = 0, column = 0;

		Token() = default;
		Token(TokenKind kind, uint32_t extra, const tea::string& text, uint32_t line, uint32_t column)
			: kind(kind), extra(extra), text(text), line(line), column(column) {
		}
	};

	class Lexer {
	public:
		tea::Context& ctx;
		
		uint32_t fsrc;
		const char* src;
		const char* pos;
		uint32_t line = 1, column = 1;

		Token ahead[2];
		uint32_t count = 0;

		Lexer(tea::Context& ctx, uint32_t fsrc);

		Token lex();
		void advance(uint32_t n = 1);
		void skipbutt();

		Token next();
		const Token& peek(uint32_t n = 0); // n < 2
	};

} // namespace tea::frontend
