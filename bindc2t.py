
import re
import sys
from pathlib import Path

import tree_sitter_cpp as tscpp
from tree_sitter import Language, Parser

inputPath = Path(sys.argv[1])
outputPath = Path(sys.argv[2])

parser = Parser(Language(tscpp.language()))

def text(source, node):
	return source[node.start_byte:node.end_byte].decode()

def declname(source, node):
	if node is None:
		return ""
	if node.type in ("identifier", "field_identifier", "type_identifier", "operator_name"):
		return text(source, node)
	return declname(source, node.child_by_field_name("declarator"))

def paramsof(source, node):
	if node is None:
		return []

	result = []
	for param in node.named_children:
		if param.type == "variadic_parameter":
			result.append("...")
		elif param.type == "parameter_declaration":
			ctype = decltype(source, param)
			name = declname(source, param.child_by_field_name("declarator"))
			if ctype:
				result.append(f"{ctype} {name}".strip())
	return result

# fuck you cdecl
# gcc = gnu crime community
# fuck you darius amodei
# fuck you sonicle
# thank you ddr4
def convty(cty):
	cty = " ".join(cty.replace("const", "const ").replace("*", " * ").split())
	if cty.startswith("func("):
		match = re.fullmatch(r"func\((.*)\)\((.*)\)\s*\**", cty)
		if not match:
			return None

		ret, args = match.groups()
		params = [convty(x.strip()) for x in args.split(",") if x.strip()]
		ret = convty(ret)

		if ret is None or any(x is None for x in params):
			return None
		return f"func({ret})({', '.join(params)})*"

	result = []
	nptr = 0
	signed = True
	constant = False
	pconstant = False

	for part in cty.split():
		if part == "const":
			if nptr > 0:
				pconstant = True
			else:
				constant = True
		elif part == "unsigned":
			signed = False
		elif part == "signed":
			signed = True
		elif part == "*":
			nptr += 1
		else:
			result.append(part)

	base = " ".join(result)

	aliases = {
		"void": "void",
		"_Bool": "bool",
		"bool": "bool",
		"char": "char",
		"short": "short",
		"short int": "short",
		"int": "int",
		"long": "long",
		"long int": "long",
		"long long": "long",
		"long long int": "long",
		"float": "float",
		"double": "double",
		"long double": "double",
		"uint64_t": "unsigned long",
		"int64_t": "long",
	}

	teaty = aliases.get(base, base)
	if not signed and teaty in ("char", "short", "int", "long"):
		teaty = "unsigned " + teaty

	if teaty == "char" and constant and nptr >= 1:
		teaty = "string"
		nptr -= 1
		constant = pconstant # ihateitinhereihateitinhereihateitinhereihateitinhereihateitinhereihateitinhereihateitinhereihateitinhereihateitinhereihateitinhereihateitinhere
	if constant:
		teaty = "const " + teaty
	return teaty + "*" * nptr

def typename(source, node):
	if node is None:
		return ""

	if node.type in ("pointer_declarator", "abstract_pointer_declarator"):
		inner = node.child_by_field_name("declarator")
		if inner is None:
			inner = node.child_by_field_name("type")
		return typename(source, inner) + "*"
	elif node.type in ("reference_declarator", "abstract_reference_declarator"):
		return typename(source, node.child_by_field_name("declarator")) + "&"
	elif node.type == "function_declarator":
		params = paramsof(source, node.child_by_field_name("parameters"))
		return f"func({', '.join(params)})"
	elif node.type in ("parenthesized_declarator", "attributed_declarator"):
		return typename(source, node.child_by_field_name("declarator"))
	elif node.type in ("primitive_type", "type_identifier", "sized_type_specifier"):
		return text(source, node)
	else:
		return text(source, node)

def decltype(source, declaration):
	typenode = declaration.child_by_field_name("type")
	declnode = declaration.child_by_field_name("declarator")
	if typenode is None:
		return None

	ctype = text(source, typenode)
	qualifiers = [
		text(source, child)
		for child in declaration.children
		if child.type == "type_qualifier"
	]
	ctype = " ".join(qualifiers + [ctype])

	if declnode:
		if declnode.type in ("pointer_declarator", "abstract_pointer_declarator"):
			ctype += " *"
		elif declnode.type in ("reference_declarator", "abstract_reference_declarator"):
			ctype += " &"
		elif declnode.type == "function_declarator":
			params = paramsof(source, declnode.child_by_field_name("parameters"))
			ctype = f"func({ctype})({', '.join(params)})*"
		elif declnode.type == "array_declarator":
			ctype += "*"

	return convty(ctype)

def function(source, node, method=False):
	decl = node.child_by_field_name("declarator")
	if decl is None:
		return None

	while decl.type in ("pointer_declarator", "parenthesized_declarator"):
		decl = decl.child_by_field_name("declarator")

	if decl is None or decl.type != "function_declarator":
		return None

	name_node = decl.child_by_field_name("declarator")
	name = declname(source, name_node)
	if not name:
		return None

	params = paramsof(source, decl.child_by_field_name("parameters"))
	if name.startswith("~"):
		return f"~{name[1:]}({', '.join(params)})"

	typename = node.child_by_field_name("type")
	if typename is None:
		return f"{name}({', '.join(params)})"

	ret = convty(text(source, typename) + " *" * (1 if node.child_by_field_name("declarator").type == "pointer_declarator" else 0))
	if ret is None:
		return None
	
	if method:
		return f"public import func {name}({', '.join(params)}) -> {ret};"
	return f"import func {name}({', '.join(params)}) -> {ret};"

def constructor(source, node):
	decl = node.child_by_field_name("declarator")
	if decl is None or decl.type != "function_declarator":
		return None

	name = declname(source, decl.child_by_field_name("declarator"))
	if not name:
		return None

	params = paramsof(source, decl.child_by_field_name("parameters"))
	body = node.child_by_field_name("body")
	if body is None:
		return f"{name}({', '.join(params)})"

	content = text(source, body)
	content = content[1:-1].strip()
	if content:
		content = "\n".join("\t" + line for line in content.splitlines())

	return f"{name}({', '.join(params)})\n{content}\nend"

def destructor(source, node):
	decl = node.child_by_field_name("declarator")
	if decl is None:
		return None

	name = declname(source, decl)
	if not name.startswith("~"):
		return None

	body = node.child_by_field_name("body")
	if body is None:
		return f"{name}()"

	content = text(source, body)[1:-1].strip()
	if content:
		content = "\n".join("\t" + line for line in content.splitlines())
	return f"{name}()\n{content}\nend"

def struct(source, node):
	name = node.child_by_field_name("name")
	body = node.child_by_field_name("body")
	if name is None or body is None:
		return None

	fields = []
	methods = []
	classname = text(source, name)
	for member in body.named_children:
		if member.type == "field_declaration":
			decl = member.child_by_field_name("declarator")
			if decl is None:
				continue

			if decl.type == "function_declarator":
				result = function(source, member, True)
				if result:
					methods.append(result)
				continue

			field = declname(source, decl)
			ctype = decltype(source, member)
			if field and ctype:
				fields.append(f"\tpublic var {field}: {ctype};")

		elif member.type in ("function_definition", "declaration"):
			decl = member.child_by_field_name("declarator")
			if decl is None or decl.type != "function_declarator":
				continue

			mname = declname(source, decl.child_by_field_name("declarator"))
			if mname == classname:
				result = constructor(source, member)
			elif mname == "~" + classname:
				result = destructor(source, member)
			else:
				result = function(source, member, True)

			if result:
				methods.append(result)

	content = fields + ["\t" + x.replace("\n", "\n\t") for x in methods]
	return f"class {classname}\n" + "\n".join(content) + "\nend"

def errorsof(root, source):
	source = source.encode() if isinstance(source, str) else source
	lines = source.splitlines()
	errors = []

	def visit(node):
		if node.type == "ERROR" or node.is_missing:
			row, col = node.start_point
			line = lines[row].decode()
			msg = f"expected {node.type}" if node.is_missing else "unexpected syntax"
			errors.append(f"{row+1}:{col+1}: {msg}\n  {line}\n  {' ' * col}^")

		for child in node.children:
			visit(child)

	visit(root)
	return errors

def bind(source):
	source = source.encode()
	tree = parser.parse(source)

	if tree.root_node.has_error:
		print("\n".join(errorsof(tree.root_node, source)))
		return []

	bindings = []
	def walk(node):
		for child in node.named_children:
			if child.type == "namespace_definition":
				walk(child.child_by_field_name("body"))
			elif child.type == "struct_specifier":
				result = struct(source, child)
				if result:
					bindings.append(result)
			elif child.type == "class_specifier":
				result = struct(source, child)
				if result:
					bindings.append(result)
			elif child.type == "declaration":
				result = function(source, child)
				if result:
					bindings.append(result)
			elif child.type == "template_declaration":
				continue

	definitions = [
		child for child in tree.root_node.named_children
		if child.type == "function_definition"
	]

	walk(tree.root_node)
	return bindings

def main():
	hfiles = [inputPath] if inputPath.is_file() else inputPath.rglob("*.h")

	for h in hfiles:
		caca = h.read_text(encoding="utf-8")
		caca = re.sub(r"\b[A-Z_][A-Z0-9_]*\s*\([^()]*\)", "", caca)
		caca = bind(caca)
		if not caca:
			continue

		outputPath.mkdir(parents=True, exist_ok=True)
		(outputPath / f"{h.stem}.tea").write_text(
			f'// Auto-generated\n@!module("{h.stem}")\n\n'
			+ "\n\n".join(caca) + "\n",
			encoding="utf-8",
			newline="\n"
		)


if __name__ == "__main__":
	main()

