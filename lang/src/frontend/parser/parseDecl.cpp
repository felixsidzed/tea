#include "frontend/AST.h"
#include "frontend/Parser.h"

#include <filesystem>

namespace fs = std::filesystem;

namespace tea::frontend {

	void Parser::parseUsing(AST::Tree* tree) {
		Token at = cur();
		tea::string moduleName = consume(TokenKind::String).text;
		std::string fileName(moduleName + ".tea"); // TODO: only append the suffix when missing // probably

		uint32_t mfsrc = tea::badid;
		for (const auto& lookup : ctx.importLookup) {
			mfsrc = ctx.sources.load((fs::path(std::string(lookup)) / fileName).string().c_str());
			if (mfsrc != tea::badid)
				break;
		}

		if (mfsrc == tea::badid) {
			ctx.diag.error({ fsrc, at.line, at.column }, ErrorCode::ImportError, "failed to import module '%s': could not to open file", moduleName.c());
			return;
		}
		consume(TokenKind::Semicolon);

		AST::Tree imported = Parser(ctx, mfsrc).parse();
		if (ctx.diag.hasError)
			return;

		tea::string* prefix = nullptr;
		#define checkMissingPrefix() if (!prefix) { ctx.diag.error({ mfsrc, node->line, node->column }, ErrorCode::ImportError, "missing @!module attribute"); return; }

		for (auto& node : imported) {
			if (auto attr = AST::nodecast<AST::AttributeNode>(node)) {
				if (attr->extra != (uint32_t)AST::GlobalAttribute::Module)
					continue;

				if (attr->params.size != 1 || attr->params[0]->getEKind() != AST::ExprKind::String) {
					ctx.diag.error({ mfsrc, attr->line, attr->column }, ErrorCode::ImportError, "@!module expects a constant string");
					return;
				}
				prefix = &((AST::LiteralNode*)attr->params[0].get())->value;
			} else if (auto fn = AST::nodecast<AST::FunctionNode>(node)) {
				if (fn->vis == AST::StorageClass::Private)
					continue;
				checkMissingPrefix();

				fn->name = *prefix + "::" + fn->name;
				fn->body.clear();
				fn->variables.clear();
				tree->emplace(std::move(node));
			} else if (auto cls = AST::nodecast<AST::ClassNode>(node)) {
				checkMissingPrefix();

				ctx.types.renameStruct(cls->type, *prefix + "::" + cls->type->name); // 🤫🤫🤫🤫🤫🤫🤫🤫🤫🤫🤫🤫🤫🤫🤫🤫🤫🤫🤫🤫🤫🤫🤫🤫🤫🤫🤫
				for (const auto& method : cls->methods)
					method->body.clear();
				tree->emplace(std::move(node));
			} // R.I.P "why? to like subscribe and hit that bell eat sleep reproduce" (bcbbf4e-663dbd9 @ origin/main)
		}
	}

	std::unique_ptr<AST::ClassNode> Parser::parseClass() {
		auto node = make<AST::ClassNode>(lexer.next());
		tea::string name = consume(TokenKind::Identf).text;

		while (!match(KeywordKind::End)) {
			if (match(TokenKind::At)) {
				pending.emplace(parseAttr());
				continue;
			}

			if (!is(KeywordKind::Public) && !is(KeywordKind::Private))
				unexpected();
			auto vis = (AST::StorageClass)lexer.next().extra;

			if (match(KeywordKind::Import))
				node->methods.emplace(parseFunction(vis, true));
			else if (is(KeywordKind::Func))
				node->methods.emplace(parseFunction(vis, false));
			else if (is(KeywordKind::Var)) {
				rejectAttrs();
				auto var = parseVariable();
				consume(TokenKind::Semicolon);
				node->fields.emplace(std::make_unique<AST::GlobalVariableNode>(var->name, var->type, std::move(var->initializer), vis, var->line, var->column));
			} else
				unexpected();
		}
		rejectAttrs();

		tea::vector<Type*> body;
		for (const auto& field : node->fields)
			body.emplace(field->type);
		node->type = ctx.types.Struct(body.data, body.size, name, StructKind::None);

		for (const auto& method : node->methods)
			method->params.emplace_front(ctx.types.Pointer(node->type), "this");

		return node;
	}

	std::unique_ptr<AST::FunctionNode> Parser::parseFunction(AST::StorageClass vis, bool isImport) {
		Token at = consume(KeywordKind::Func);
		tea::string name = consume(TokenKind::Identf).text;
		auto [vararg, params] = parseParams();

		Type* returnType = nullptr;
		if (match(TokenKind::Arrow))
			returnType = parseType();
		else if (isImport)
			unexpected();

		auto node = make<AST::FunctionNode>(at, vis, name, params, returnType, vararg);
		applyAttrs(node.get());

		if (isImport)
			consume(TokenKind::Semicolon);
		else {
			func = node.get();
			parseBlock(&node->body);
			func = nullptr;
		}

		return node;
	}

	std::unique_ptr<AST::VariableNode> Parser::parseVariable() {
		Token at = consume(KeywordKind::Var);
		tea::string name = consume(TokenKind::Identf).text;

		Type* type = match(TokenKind::Colon) ? parseType() : nullptr;
		std::unique_ptr<AST::ExpressionNode> initializer;
		if (match(TokenKind::Assign))
			initializer = parseExpression();

		if (!type && !initializer)
			ctx.diag.error({ fsrc, at.line, at.column }, ErrorCode::UnableToDeduceType, "can't deduce a type without an initializer");

		return make<AST::VariableNode>(at, name, type, std::move(initializer));
	}

	std::pair<bool, tea::vector<std::pair<Type*, tea::string>>> Parser::parseParams() {
		bool vararg = false;
		tea::vector<std::pair<Type*, tea::string>> params;

		consume(TokenKind::Lpar);
		if (!match(TokenKind::Rpar)) {
			do {
				if ((vararg = match(TokenKind::Ellipsis)))
					break;

				Type* type = parseType();
				params.emplace(type, consume(TokenKind::Identf).text);
			} while (match(TokenKind::Comma));
			consume(TokenKind::Rpar);
		}

		return { vararg, params };
	}

} // tea::frontend
