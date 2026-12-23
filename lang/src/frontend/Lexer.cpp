#include "frontend/Lexer.h"

#include "core/tea.h"
#include "core/context.h"

#define make(kind, text, extra) Token(kind, extra, text, startLine, startCol)
#define slice(kind, extra) make(kind, tea::string(start, (uint32_t)(pos - start)), extra)
#define op(kind, len) (advance(len), slice(kind, 0))

static const char* keywords[] = {
	"public", "private", "import",
	//"macro",
	"if", "else", "elseif", "do", "while", "for", "break", "continue",
	"func", "return", "end", "var",
	"class"
};

static bool isKeyword(const char* word, uint32_t len, int* idx) {
	for (uint32_t i = 0; i < TEA_COUNTOF(keywords); i++)
		if (strlen(keywords[i]) == len && !strncmp(word, keywords[i], len)) {
			*idx = i;
			return true;
		}
	return false;
}

static char unescape(const char*& p) {
	p++;
	char c = *p;

	switch (c) {
	case 'n': return '\n';
	case 'r': return '\r';
	case 't': return '\t';
	case 'v': return '\v';
	case 'f': return '\f';
	case 'b': return '\b';
	case 'a': return '\a';
	case '\\':return '\\';
	case '\'':return '\'';
	case '"': return '"';

	case '0': case '1': case '2': case '3':
	case '4': case '5': case '6': case '7': {
		int v = 0, count = 0;
		while (*p >= '0' && *p <= '7' && count < 3) {
			v = (v << 3) | (*p - '0');
			p++; count++;
		}
		p--;
		return (char)v;
	}

	case 'x': {
		p++;
		int v = 0;
		if (!isxdigit(*p)) return 0;
		while (isxdigit(*p)) {
			v = (v << 4) | (isdigit(*p) ? *p - '0' : tolower(*p) - 'a' + 10);
			p++;
		}
		p--;
		return (char)v;
	}

	default:
		return c;
	}
}

namespace tea::frontend {

	Lexer::Lexer(tea::Context& ctx, uint32_t fsrc)
		: ctx(ctx), fsrc(fsrc), src(ctx.sources.contentsof(fsrc)), pos(src) {
	}

	const Token& Lexer::peek(uint32_t n) {
		while (count <= n)
			ahead[count++] = lex();
		return ahead[n];
	}

	Token Lexer::next() {
		peek();
		Token token = std::move(ahead[0]);
		ahead[0] = std::move(ahead[1]);
		count--;
		return token;
	}

	void Lexer::advance(uint32_t n) {
		while (n--) {
			if (*pos++ == '\n')
				line++, column = 1;
			else
				column++;
		}
	}

	void Lexer::skipbutt() {
		while (true) {
			if (*pos > 0 && isspace(*pos))
				advance();
			else if (pos[0] == '/' && pos[1] == '/')
				while (*pos && *pos != '\n')
					advance();
			else
				return;
		}
	}

	Token Lexer::lex() {
		skipbutt();

		const uint32_t startLine = line, startCol = column;
		const char* start = pos;

		if (*pos <= 0)
			return make(TokenKind::EndOfFile, "", 0);

		const char c = *pos, n = pos[1];

		if (isalpha(c) || c == '_') {
			while (*pos > 0 && (isalnum(*pos) || *pos == '_'))
				advance();

			int i = 0;
			if (isKeyword(start, (uint32_t)(pos - start), &i))
				return slice(TokenKind::Keyword, (uint32_t)i);
			return slice(TokenKind::Identf, 0);
		}

		if (isdigit(c) || (c == '-' && isdigit(n))) {
			advance();
			while (isdigit(*pos))
				advance();

			if (c == '0' && (*pos == 'x' || *pos == 'X')) {
				advance();
				while (isxdigit(*pos))
					advance();
				return slice(TokenKind::Int, 0);
			}

			if (*pos != '.' || !isdigit(pos[1]))
				return slice(TokenKind::Int, 0);

			advance();
			while (isdigit(*pos))
				advance();

			if (*pos != 'f' && *pos != 'F')
				return slice(TokenKind::Double, 0);

			advance();
			return slice(TokenKind::Float, 0);
		}

		switch (c) {
		case '(': return op(TokenKind::Lpar, 1);
		case ')': return op(TokenKind::Rpar, 1);
		case '[': return op(TokenKind::Lbrac, 1);
		case ']': return op(TokenKind::Rbrac, 1);
		case ';': return op(TokenKind::Semicolon, 1);
		case ',': return op(TokenKind::Comma, 1);
		case '+': return op(TokenKind::Add, 1);
		case '*': return op(TokenKind::Star, 1);
		case '/': return op(TokenKind::Div, 1);
		case '~': return op(TokenKind::Tilde, 1);
		case '^': return op(TokenKind::Bxor, 1);
		case '@': return op(TokenKind::At, 1);
		case '.': return n == '.' && pos[2] == '.' ? op(TokenKind::Ellipsis, 3) : op(TokenKind::Dot, 1);
		case '-': return n == '>' ? op(TokenKind::Arrow, 2) : op(TokenKind::Sub, 1);
		case '=': return n == '=' ? op(TokenKind::Eq, 2) : op(TokenKind::Assign, 1);
		case '!': return n == '=' ? op(TokenKind::Neq, 2) : op(TokenKind::Not, 1);
		case '<': return n == '=' ? op(TokenKind::Le, 2) : n == '<' ? op(TokenKind::Shl, 2) : op(TokenKind::Lt, 1);
		case '>': return n == '=' ? op(TokenKind::Ge, 2) : n == '>' ? op(TokenKind::Shr, 2) : op(TokenKind::Gt, 1);
		case '&': return n == '&' ? op(TokenKind::And, 2) : op(TokenKind::Amp, 1);
		case '|': return n == '|' ? op(TokenKind::Or, 2) : op(TokenKind::Bor, 1);
		case ':': return n == ':' ? op(TokenKind::Scope, 2) : op(TokenKind::Colon, 1);

		case '"': {
			advance();
			tea::string buffer;
			while (*pos && *pos != '"') {
				if (*pos == '\\') {
					const char* p = pos;
					buffer += unescape(p);
					advance((uint32_t)(p - pos) + 1);
				} else {
					buffer += *pos;
					advance();
				}
			}
			if (!*pos)
				ctx.diag.error({ fsrc, startLine, startCol }, ErrorCode::UnterminatedStringLiteral, "unterminated string");
			else
				advance();
			return make(TokenKind::String, buffer, 1);
		}

		case '\'': {
			advance();
			if (!*pos)
				ctx.diag.error({ fsrc, startLine, startCol }, ErrorCode::UnterminatedStringLiteral, "unterminated char");
			const char* p = pos;
			char value = *p == '\\' ? unescape(p) : *p;
			if (*pos)
				advance((uint32_t)(p - pos) + 1);
			if (*pos != '\'')
				ctx.diag.error({ fsrc, startLine, startCol }, ErrorCode::InvalidCharacter, "bad char literal");
			else
				advance();
			return make(TokenKind::Char, tea::string(&value, 1), 1);
		}

		default:
			ctx.diag.error({ fsrc, startLine, startCol }, ErrorCode::InvalidCharacter, "unexpected character '%c'", c);
			advance();
			return lex();
		}
	}

} // namespace tea::frontend
