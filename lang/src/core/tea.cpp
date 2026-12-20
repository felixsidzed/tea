#include "core/tea.h"

#include "core/context.h"
#include "mir/dump.h"
#include "codegen.h"
#include "frontend/Lexer.h"
#include "frontend/Parser.h"
#include "frontend/Analyzer.h"

#include "backends/LLVMLowering.h"
#include "backends/LuauLowering.h"

namespace tea {
	void compile(
		Context& ctx, uint32_t fsrc,
		const char* outfile, const char* fqTarget,
		const CompilerFlags& flags, uint8_t optLevel
	) {
		clock_t start = clock();

		const tea::vector<tea::frontend::Token>& tokens = tea::frontend::lex(ctx, fsrc);
		if (ctx.diag.hasError)
			return;

		tea::frontend::Parser parser(ctx);
		const tea::frontend::AST::Tree& ast = parser.parse(tokens, fsrc);
		if (ctx.diag.hasError)
			return;

		tea::frontend::Analyzer analyzer(ctx);
		analyzer.visit(ast, fsrc);
		if (ctx.diag.hasError)
			return;

		tea::string backendName = "llvm";
		tea::string target = fqTarget ? fqTarget : "";

		if (fqTarget) {
			const char* at = strchr(fqTarget, '@');
			if (at) {
				backendName = tea::string(fqTarget, at - fqTarget);
				target = at + 1;
			}
		}

		std::unique_ptr<tea::backend::Lowering> lowering = nullptr;
		if (backendName == "llvm") {
			lowering = std::make_unique<tea::backend::LLVMLowering>(ctx);
		} else if (backendName == "luau") {
			lowering = std::make_unique<tea::backend::LuauLowering>(ctx);
		} else {
			ctx.diag.fatal(TEA_NO_SOURCELOC, 0, "unknown backend '%s'", backendName.c());
			return;
		}

		const tea::vector<tea::string>& supportedTargets = lowering->supportedTargets();
		if (target.empty()) {
			target = supportedTargets[0];
		} else if (!supportedTargets.find(target)) {
			ctx.diag.fatal(TEA_NO_SOURCELOC, 1, "the backend '%s' doesn't support the target '%s'", backendName.c(), target.c());
			return;
		} else {
			ctx.diag.fatal(TEA_NO_SOURCELOC, 0, "missing target");
			return;
		}

		tea::CodeGen codegen(ctx);
		tea::CodeGen::Options coptions;
		coptions.target = target;

		auto module = codegen.emit(fsrc, ast, coptions);
		if (flags.has(CompilerFlags::DumpMIR)) {
			tea::mir::dump(module.get());
			putchar('\n');
		}

		if (ctx.diag.hasError)
			return;
		
		lowering->lower(module.get(), {
			.outfile = outfile,
			.dumpModule = flags.has(CompilerFlags::DumpFinalIR),
			.optLevel = optLevel,
		});

		double diff = (clock() - start) / (double)CLOCKS_PER_SEC;
		printf("Compilation took %ldm %lds %ldms\n",
			(long)(diff / 60),
			(long)diff % 60,
			(long)((diff - (long)diff) * 1000));
	}
}
