#pragma once

#include "mir/mir.h"
#include "frontend/AST.h"

namespace tea {

	using namespace frontend;

	struct EmissionFlags {
	public:
		enum Flag : uint8_t {
			None = 0,
			Constant = 1 << 0,
			Callee = 1 << 1
		};

		uint8_t value;

		constexpr EmissionFlags() : value(0) {}
		constexpr EmissionFlags(Flag f) : value((uint8_t)f) {}

		void set(Flag f) { value |= (uint8_t)f; }
		void clear(Flag f) { value &= ~(uint8_t)f; }
		bool has(Flag f) const { return (value & (uint8_t)f) != 0; }
		void toggle(Flag f) { value ^= (uint8_t)f; }

		EmissionFlags operator|(EmissionFlags other) const {
			EmissionFlags result;
			result.value = value | other.value;
			return result;
		}

		EmissionFlags& operator|=(EmissionFlags other) {
			value |= other.value;
			return *this;
		}
	};

	constexpr EmissionFlags operator|(EmissionFlags::Flag a, EmissionFlags::Flag b) {
		return EmissionFlags((EmissionFlags::Flag)(
			(uint8_t)a | (uint8_t)b
		));
	}

	class CodeGen {
		struct Local {
			mir::Value* loaded;
			mir::Value* allocated;
			mir::Value* initializer;

			 // thanks
			uint32_t attrs = 0;
			tea::umap<mir::VariableAttribute, mir::ValueList> attrParams;

			bool hasattr(mir::VariableAttribute attr) const { return attrs & (uint32_t)attr; }
			void addattr(mir::VariableAttribute attr, mir::ValueList&& params = {}) {
				attrs |= (uint32_t)attr;
				if (!params.empty())
					attrParams[attr] = std::move(params);
			}
			const mir::ValueList* getattrparams(mir::VariableAttribute attr) const { return attrParams.find(attr); }
		};

		tea::Context& ctx;

		mir::Builder builder;
		std::unique_ptr<mir::Module> module = nullptr;
		const tea::vector<std::pair<Type*, tea::string>>* curParams = nullptr;

		tea::map<tea::string, Local> locals;
		tea::umap<const StructType*, const AST::ClassNode*> structMap;

		mir::Value* self = nullptr;
		mir::BasicBlock* contTarget = nullptr;
		mir::BasicBlock* breakTarget = nullptr;

		uint32_t fsrc = tea::badid;

		const char* curModuleName = nullptr;

	public:
		struct Options {
			mir::DataLayout dl;
			tea::string target;
		};

		CodeGen(tea::Context& ctx) : ctx(ctx), builder(ctx) {}

		std::unique_ptr<mir::Module> emit(uint32_t fsrc, const AST::Tree& tree, const Options& options = {});

	private:
		void emitBlock(const AST::Tree* tree);
		void emitVariable(const AST::VariableNode* node);
		mir::Function* emitFunction(const AST::FunctionNode* node, const tea::string& name);
		//																									   🤫🤫🤫 if ur not 🏀🐗
		mir::Value* emitExpression(const AST::ExpressionNode* expr, EmissionFlags flags = EmissionFlags::None, uint32_t* asRef = nullptr);

		mir::Value* expr2bool(mir::Value* pred);
		mir::Value* constEval(const AST::ExpressionNode* node);
	};

} // namespace tea
