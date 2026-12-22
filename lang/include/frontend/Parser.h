#pragma once

#include "AST.h"
#include "core/tea.h"
#include "core/Type.h"
#include "core/context.h"
#include "frontend/Lexer.h"

namespace tea::frontend {
	class Parser {
	public:
		tea::Context& ctx;
		
		Lexer lexer;
		uint32_t fsrc;

		Parser(tea::Context& ctx, uint32_t fsrc) : ctx(ctx), lexer(ctx, fsrc), fsrc(fsrc) {}

		AST::Tree parse();

	private: // just this once // ##Qol4life
		AST::FunctionNode* func = nullptr;
		tea::vector<std::unique_ptr<AST::AttributeNode>> pending;

		const Token& cur() { return lexer.peek(); }
		bool is(TokenKind kind) { return cur().kind == kind; }
		bool is(KeywordKind kind) { return is(TokenKind::Keyword) && cur().extra == (uint32_t)kind; }
		bool match(TokenKind kind);
		bool match(KeywordKind kind);
		Token consume(TokenKind kind);
		Token consume(KeywordKind kind);
		void unexpected();

		template<typename T, typename... Args>
		static std::unique_ptr<T> make(const Token& at, Args&&... args) {
			return std::make_unique<T>(std::forward<Args>(args)..., at.line, at.column);
		}

		void rejectAttrs();
		void applyAttrs(AST::FunctionNode* node);
		void applyAttrs(AST::VariableNode* node);
		void applyAttrs(AST::GlobalVariableNode* node);
		std::unique_ptr<AST::AttributeNode> parseAttr();
		void invalidAttr(const AST::AttributeNode* attr);
		std::unique_ptr<AST::ExpressionNode> parseExprAttr();

		void parseUsing(AST::Tree* tree);
		void parseTopLevel(AST::Tree* tree);
		std::unique_ptr<AST::ClassNode> parseClass();
		std::unique_ptr<AST::VariableNode> parseVariable();
		std::pair<bool, tea::vector<std::pair<Type*, tea::string>>> parseParams();
		std::unique_ptr<AST::FunctionNode> parseFunction(AST::StorageClass vis, bool isImport);

		Type* parseType();
		bool isTypeStart();

		std::unique_ptr<AST::Node> parseStat();
		std::unique_ptr<AST::IfNode> parseIf();
		std::unique_ptr<AST::ForLoopNode> parseFor();
		std::unique_ptr<AST::ExpressionNode> parseCondition();
		KeywordKind parseBlock(AST::Tree* body, bool branches = false);

		std::unique_ptr<AST::ExpressionNode> parseAtom();
		std::unique_ptr<AST::ExpressionNode> parsePrimary(bool allowAssignments = true);
		tea::vector<std::unique_ptr<AST::ExpressionNode>> parseList(TokenKind terminator);
		std::unique_ptr<AST::ExpressionNode> parseExpression(bool allowAssignments = true);
		std::unique_ptr<AST::ExpressionNode> parseRhs(int minPrec, std::unique_ptr<AST::ExpressionNode> lhs);

		std::unique_ptr<AST::ExpressionNode> exprAttrEmbed(const AST::AttrExprNode* attr);
	};

} // tea::frontend
