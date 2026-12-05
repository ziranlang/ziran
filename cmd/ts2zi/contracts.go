package main

import (
	"fmt"
	"strings"

	"github.com/microsoft/TypeScript/tsc/internal/ast"
	"github.com/microsoft/TypeScript/tsc/internal/checker"
)

const contractModule = "ziran:contracts"

func (l *lowerer) contractName(node *ast.Node) string {
	if l.globals == "" || node == nil || node.Kind != ast.KindIdentifier {
		return ""
	}
	symbol := l.check.GetSymbolAtLocation(node)
	if symbol == nil {
		return ""
	}
	if symbol.Flags()&ast.SymbolFlagsAlias != 0 {
		symbol = l.check.GetAliasedSymbol(symbol)
	}
	if symbol == nil || len(symbol.Declarations()) == 0 {
		return ""
	}
	name := ""
	for _, declaration := range symbol.Declarations() {
		module := declaration.Parent
		if declaration.Kind == ast.KindVariableDeclaration {
			module = module.Parent.Parent
		}
		if module == nil || module.Kind != ast.KindModuleBlock {
			return ""
		}
		module = module.Parent
		if module == nil || module.Kind != ast.KindModuleDeclaration || module.Name().Text() != contractModule ||
			ast.GetSourceFileOfNode(declaration).FileName().AsString() != l.globals {
			return ""
		}
		name = declaration.Name().Text()
	}
	return name
}

func (l *lowerer) lowerContractImport(node *ast.Node) {
	clause := node.AsImportDeclaration().ImportClause
	if clause == nil || clause.Name() != nil || clause.AsImportClause().NamedBindings == nil ||
		clause.AsImportClause().NamedBindings.Kind != ast.KindNamedImports {
		l.fail(node, "contract.import", "import checked native contracts by name")
		return
	}
	for _, binding := range clause.AsImportClause().NamedBindings.Elements() {
		if l.contractName(binding.Name()) == "" {
			l.fail(binding, "contract.import", "the contract must come from the checked native declaration module")
			return
		}
	}
}

func (l *lowerer) contractType(node *ast.Node, expected string) bool {
	return node != nil && node.Kind == ast.KindTypeReference && l.contractName(node.AsTypeReferenceNode().TypeName) == expected
}

func (l *lowerer) lowerContractDeclaration(node *ast.Node) bool {
	if node.Kind == ast.KindTypeAliasDeclaration && l.contractType(node.Type(), "CCall") {
		args := node.Type().TypeArguments()
		if len(args) != 1 || args[0].Kind != ast.KindFunctionType {
			l.fail(node.Type(), "contract.c_call", "CCall requires an explicit function signature")
			return true
		}
		l.line(node, l.declaredName(node.Name())+" :: "+l.procedureType(args[0])+" #c_call;")
		return true
	}
	if node.Kind != ast.KindVariableStatement || node.ModifierFlags()&ast.ModifierFlagsAmbient == 0 {
		return false
	}
	list := node.AsVariableStatement().DeclarationList
	if list.Flags&ast.NodeFlagsConst == 0 {
		return false
	}
	for _, declaration := range list.AsVariableDeclarationList().Declarations.Nodes {
		typ := declaration.Type()
		switch {
		case l.contractType(typ, "Foreign"):
			l.lowerForeign(declaration)
		case l.contractType(typ, "Law"):
			l.lowerLaw(declaration)
		case l.contractType(typ, "Theorem"):
			l.lowerTheorem(declaration)
		case l.contractType(typ, "Proof"):
			l.lowerProof(declaration)
		case l.contractType(typ, "ProgramExport"), l.contractType(typ, "ScalarOverload"), l.contractType(typ, "OpenOverloads"), l.contractType(typ, "OverloadFile"), l.contractType(typ, "OverloadLoad"):
		default:
			l.fail(declaration, "contract.declaration", "ambient constants require a checked Foreign, Law, Theorem, Proof, ProgramExport, ScalarOverload, OpenOverloads, OverloadFile or OverloadLoad descriptor")
		}
	}
	return true
}

type programExport struct {
	name        string
	declaration *ast.Node
}

func (l *lowerer) collectProgramExports() {
	for _, node := range l.file.Statements.Nodes {
		if node.Kind != ast.KindVariableStatement || node.ModifierFlags()&ast.ModifierFlagsAmbient == 0 {
			continue
		}
		list := node.AsVariableStatement().DeclarationList
		for _, decl := range list.AsVariableDeclarationList().Declarations.Nodes {
			if l.contractType(decl.Type(), "ProgramExport") {
				if list.Flags&ast.NodeFlagsConst == 0 {
					l.fail(decl, "contract.program_export", "ProgramExport requires an ambient constant declaration")
					return
				}
				l.readProgramExport(decl)
			}
		}
	}
}

func (l *lowerer) readProgramExport(node *ast.Node) {
	args := node.Type().TypeArguments()
	if len(args) < 1 || len(args) > 2 || args[0].Kind != ast.KindTypeQuery {
		l.fail(node.Type(), "contract.program_export", "ProgramExport requires typeof a local procedure and an optional exported name")
		return
	}
	name := args[0].AsTypeQueryNode().ExprName
	procedure := l.declarationForName(name)
	if procedure == nil || procedure.Kind != ast.KindFunctionDeclaration || procedure.Body() == nil || procedure.Parent != l.file.AsNode() {
		l.fail(name, "contract.program_export", "ProgramExport requires a module-scope procedure with a body in the same file")
		return
	}
	symbol := l.declaredName(procedure.Name())
	if len(args) == 2 {
		if args[1].Kind != ast.KindLiteralType || args[1].AsLiteralTypeNode().Literal.Kind != ast.KindStringLiteral ||
			!compileSymbol(args[1].AsLiteralTypeNode().Literal.Text()) {
			l.fail(args[1], "contract.program_export", "the exported name must be a native identifier string literal")
			return
		}
		symbol = args[1].AsLiteralTypeNode().Literal.Text()
	}
	if l.programExports == nil {
		l.programExports = make(map[*ast.Node]programExport)
	}
	if _, duplicate := l.programExports[procedure]; duplicate {
		l.fail(node, "contract.program_export", "a procedure can have only one ProgramExport descriptor")
		return
	}
	l.programExports[procedure] = programExport{symbol, node}
}

func (l *lowerer) lowerForeign(node *ast.Node) {
	args := node.Type().TypeArguments()
	if len(args) != 3 || args[0].Kind != ast.KindFunctionType || args[1].Kind != ast.KindLiteralType || args[2].Kind != ast.KindLiteralType {
		l.fail(node.Type(), "contract.foreign", "Foreign requires an explicit signature, library and exported symbol")
		return
	}
	library, procedure := args[1].AsLiteralTypeNode().Literal, args[2].AsLiteralTypeNode().Literal
	for _, value := range []*ast.Node{library, procedure} {
		if value.Kind != ast.KindStringLiteral || value.Text() == "" || strings.ContainsAny(value.Text(), "\x00\r\n") {
			l.fail(value, "contract.foreign", "the library and symbol must be nonempty string literals")
			return
		}
	}
	name := l.declaredName(node.Name())
	external := " " + quoteZiran(procedure.Text())
	if library.Text() == "host_api" {
		if procedure.Text() != name {
			l.fail(procedure, "contract.foreign", "a host capability uses its declared procedure name")
			return
		}
		external = ""
	}
	alias := fmt.Sprintf("__ts_foreign_%d", len(l.aliases))
	l.aliases = append(l.aliases, emittedAlias{lines: []emittedLine{{l.span(library), alias + " :: #system_library " + quoteZiran(library.Text()) + ";"}}})
	signature := l.procedureSignature(args[0], false)
	l.line(node, name+" :: "+signature+" #foreign "+alias+external+";")
}

func (l *lowerer) lowerLaw(node *ast.Node) {
	args := node.Type().TypeArguments()
	if len(args) != 1 || args[0].Kind != ast.KindTypeQuery {
		l.fail(node.Type(), "contract.law", "Law requires typeof a checked zero-argument predicate")
		return
	}
	predicate := args[0].AsTypeQueryNode().ExprName
	l.line(node, "#law "+l.declaredName(node.Name())+" custom "+l.reference(predicate)+"();")
}

func (l *lowerer) declarationForName(node *ast.Node) *ast.Node {
	symbol := l.check.GetSymbolAtLocation(node)
	if symbol != nil && symbol.Flags()&ast.SymbolFlagsAlias != 0 {
		symbol = l.check.GetAliasedSymbol(symbol)
	}
	if symbol == nil || len(symbol.Declarations()) != 1 {
		return nil
	}
	return symbol.Declarations()[0]
}

func (l *lowerer) lowerTheorem(node *ast.Node) {
	args := node.Type().TypeArguments()
	if len(args) != 1 || args[0].Kind != ast.KindTypeQuery {
		l.fail(node.Type(), "contract.theorem", "Theorem requires typeof a named predicate")
		return
	}
	name := args[0].AsTypeQueryNode().ExprName
	predicate := l.declarationForName(name)
	if predicate == nil || predicate.Kind != ast.KindFunctionDeclaration || len(predicate.TypeParameters()) != 0 || len(predicate.Parameters()) == 0 {
		l.fail(name, "contract.theorem", "the predicate must declare explicit quantified parameters")
		return
	}
	var variables, parameters []string
	for _, parameter := range predicate.Parameters() {
		spec := parameter.AsParameterDeclaration()
		if spec.Type == nil || spec.Initializer != nil || spec.QuestionToken != nil || spec.DotDotDotToken != nil {
			l.fail(parameter, "contract.theorem", "quantified parameters require explicit types and fixed arity")
			return
		}
		variable := l.name(parameter.Name())
		variables = append(variables, variable)
		parameters = append(parameters, variable+": "+l.typeNode(spec.Type))
	}
	l.line(node, "#law "+l.declaredName(node.Name())+" theorem "+strings.Join(parameters, ", ")+" => "+l.reference(name)+"("+strings.Join(variables, ", ")+");")
}

func (l *lowerer) lowerProof(node *ast.Node) {
	args := node.Type().TypeArguments()
	if len(args) != 2 || args[0].Kind != ast.KindTypeQuery || args[1].Kind != ast.KindTupleType {
		l.fail(node.Type(), "contract.proof", "Proof requires typeof a theorem and a tuple of typed proof steps")
		return
	}
	name := args[0].AsTypeQueryNode().ExprName
	claim := l.declarationForName(name)
	if claim == nil || claim.Kind != ast.KindVariableDeclaration || ast.GetSourceFileOfNode(claim) != l.file || !l.contractType(claim.Type(), "Theorem") {
		l.fail(name, "contract.proof", "the proof must name a checked theorem declared in this module")
		return
	}
	l.line(node, "#proof "+l.name(name)+" {")
	for _, step := range args[1].AsTupleTypeNode().Elements.Nodes {
		l.line(step, l.proofStep(step))
	}
	l.line(node, "}")
}

func (l *lowerer) proofStep(step *ast.Node) string {
	if step.Kind == ast.KindLiteralType {
		literal := step.AsLiteralTypeNode().Literal
		if literal.Kind == ast.KindStringLiteral {
			switch literal.Text() {
			case "refl", "ring", "cases":
				return literal.Text() + ";"
			}
		}
	}
	if step.Kind == ast.KindTupleType {
		parts := step.AsTupleTypeNode().Elements.Nodes
		if len(parts) == 2 && parts[0].Kind == ast.KindLiteralType && parts[1].Kind == ast.KindTypeQuery {
			operator := parts[0].AsLiteralTypeNode().Literal
			if operator.Kind == ast.KindStringLiteral && operator.Text() == "unfold" {
				name := parts[1].AsTypeQueryNode().ExprName
				return "unfold " + l.reference(name) + ";"
			}
		}
	}
	return l.fail(step, "contract.proof_step", "expected refl, ring, cases or an unfold step naming a procedure")
}

func (l *lowerer) lowerContractCall(node *ast.Node, name string) string {
	args := node.AsCallExpression().Arguments.Nodes
	types := node.TypeArguments()
	switch name {
	case "checks":
		if len(args) == 1 && len(types) <= 1 {
			return "(#checks (" + l.expression(args[0]) + "))"
		}
	case "typeInfo":
		if len(args) == 0 && len(types) == 1 {
			return "type_info(" + l.typeNode(types[0]) + ")"
		}
	case "run":
		return l.fail(node, "contract.run", "run requires a top-level constant initializer")
	case "modify":
		return l.fail(node, "contract.modify", "modify must be the first statement of a generic procedure")
	case "nativeDefined":
		return l.fail(node, "contract.condition", "nativeDefined requires a compile-time if condition or a module const initializer")
	case "nativeUnreachable":
		return l.fail(node, "contract.unreachable", "nativeUnreachable requires a standalone statement")
	case "nativeZero":
		return l.nativeZero(node)
	case "nativeOverload", "nativeOpenOverload":
		return l.lowerScalarOverloadCall(node, name)
	case "nativeBinary":
		return l.nativeScalarOperation(node, false)
	case "nativeUnary":
		return l.nativeScalarOperation(node, true)
	case "nativeScalarAssign":
		return l.fail(node, "contract.scalar_assignment", "nativeScalarAssign requires a standalone write statement")
	case "nativePtrCast":
		if len(args) == 1 && len(types) == 1 {
			return "cast(*" + l.typeNode(types[0]) + ")(" + l.expression(args[0]) + ")"
		}
	case "nativePtrFromInteger":
		if len(args) == 1 && len(types) == 1 {
			return "cast(*" + l.typeNode(types[0]) + ")(" + l.expression(args[0]) + ")"
		}
	case "nativePtrAt":
		if len(args) == 2 && len(types) <= 1 {
			if l.check.GetTypeAtLocation(node).Flags()&checker.TypeFlagsVoid != 0 {
				return l.fail(node, "contract.pointer_index", "indexing requires a non-null pointer to concrete native storage")
			}
			return "(" + l.expression(args[0]) + ")[" + l.expression(args[1]) + "]"
		}
	case "nativePtrSetAt":
		return l.fail(node, "contract.pointer_set", "nativePtrSetAt requires a standalone write statement")
	}
	return l.fail(node, "contract.call", "invalid arguments to checked native contract "+name)
}

// A build guard is closed over checked contracts, boolean literals and module
// constants built from them. Runtime values must never enter a native #if.
type compileConditionBinding struct {
	value  string
	marked bool
	active bool
}

func (l *lowerer) compileCondition(node *ast.Node) (string, bool) {
	return l.compileConditionWithBindings(node, make(map[*ast.Symbol]compileConditionBinding))
}

func (l *lowerer) compileConditionWithBindings(node *ast.Node, bindings map[*ast.Symbol]compileConditionBinding) (string, bool) {
	switch node.Kind {
	case ast.KindTrueKeyword:
		return "true", false
	case ast.KindFalseKeyword:
		return "false", false
	case ast.KindParenthesizedExpression:
		return l.compileConditionWithBindings(node.Expression(), bindings)
	case ast.KindIdentifier, ast.KindPropertyAccessExpression:
		name := node
		if node.Kind == ast.KindPropertyAccessExpression {
			name = node.Name()
		}
		symbol := l.check.GetSymbolAtLocation(name)
		if symbol != nil && symbol.Flags()&ast.SymbolFlagsAlias != 0 {
			symbol = l.check.GetAliasedSymbol(symbol)
		}
		if symbol == nil || len(symbol.Declarations()) != 1 {
			return "", false
		}
		if binding, ok := bindings[symbol]; ok {
			if binding.active {
				return "", false
			}
			if binding.value != "" && binding.marked {
				return l.expression(node), true
			}
			return binding.value, binding.marked
		}
		declaration := symbol.Declarations()[0]
		if declaration.Kind != ast.KindVariableDeclaration || declaration.Initializer() == nil ||
			declaration.Parent.Kind != ast.KindVariableDeclarationList || declaration.Parent.Flags&ast.NodeFlagsConst == 0 ||
			declaration.Parent.Parent.Kind != ast.KindVariableStatement || declaration.Parent.Parent.Parent.Kind != ast.KindSourceFile {
			return "", false
		}
		bindings[symbol] = compileConditionBinding{active: true}
		value, marked := l.compileConditionWithBindings(declaration.Initializer(), bindings)
		bindings[symbol] = compileConditionBinding{value: value, marked: marked}
		if value == "" {
			return "", marked
		}
		if marked {
			return l.expression(node), true
		}
		// Ordinary boolean constants remain ordinary storage when imported.
		// Inline their closed value instead of reading that storage in #if.
		return value, false
	case ast.KindPrefixUnaryExpression:
		unary := node.AsPrefixUnaryExpression()
		if unary.Operator == ast.KindExclamationToken {
			if inner, marked := l.compileConditionWithBindings(unary.Operand, bindings); inner != "" || marked {
				return "(!(" + inner + "))", marked
			}
		}
	case ast.KindCallExpression:
		if l.contractName(ast.SkipParentheses(node.Expression())) == "nativeDefined" {
			args := node.Arguments()
			if len(args) != 1 || args[0].Kind != ast.KindStringLiteral || !compileSymbol(args[0].Text()) {
				return l.fail(node, "contract.defined", "nativeDefined requires a literal native define name"), true
			}
			// Native #defined returns integer 0 or 1; the TS contract is bool.
			return "(#defined(" + args[0].Text() + ") != 0)", true
		}
	case ast.KindBinaryExpression:
		binary := node.AsBinaryExpression()
		operator := ""
		switch binary.OperatorToken.Kind {
		case ast.KindEqualsEqualsEqualsToken, ast.KindExclamationEqualsEqualsToken:
			if test, matched := l.compileEnumComparison(binary.Left, binary.Right, binary.OperatorToken.Kind); matched {
				return test, true
			}
			if test, matched := l.compileEnumComparison(binary.Right, binary.Left, binary.OperatorToken.Kind); matched {
				return test, true
			}
			operator = " == "
			if binary.OperatorToken.Kind == ast.KindExclamationEqualsEqualsToken {
				operator = " != "
			}
		case ast.KindAmpersandAmpersandToken:
			operator = " && "
		case ast.KindBarBarToken:
			operator = " || "
		}
		if operator != "" {
			left, leftMarked := l.compileConditionWithBindings(binary.Left, bindings)
			right, rightMarked := l.compileConditionWithBindings(binary.Right, bindings)
			marked := leftMarked || rightMarked
			if left != "" && right != "" {
				return "(" + left + operator + right + ")", marked
			}
			if marked {
				return l.fail(node, "contract.condition", "compile-time guards require compile-time operands"), true
			}
		}
	}
	return "", false
}

func (l *lowerer) lowerCompileBinding(declaration *ast.Node, allowed bool) bool {
	if !allowed || declaration.Name().Kind != ast.KindIdentifier || declaration.Initializer() == nil {
		return false
	}
	value, marked := l.compileCondition(declaration.Initializer())
	if !marked {
		return false
	}
	l.line(declaration, l.declaredName(declaration.Name())+" :: "+value+";")
	return true
}

func (l *lowerer) compileEnumComparison(value, member *ast.Node, operator ast.Kind) (string, bool) {
	enumeration := ""
	switch l.contractName(ast.SkipParentheses(value)) {
	case "nativeTarget":
		enumeration = "TARGET"
	case "nativeOS":
		enumeration = "OS"
	default:
		return "", false
	}
	member = ast.SkipParentheses(member)
	if member.Kind != ast.KindPropertyAccessExpression || member.Expression().Kind != ast.KindIdentifier ||
		member.Expression().Text() != enumeration || !l.isNative(member.Expression()) {
		return l.fail(member, "contract.condition", "compare against a native "+enumeration+" enumerator"), true
	}
	comparison := " == "
	if operator == ast.KindExclamationEqualsEqualsToken {
		comparison = " != "
	}
	return enumeration + comparison + "." + l.name(member.Name()), true
}

func compileSymbol(name string) bool {
	if name == "" {
		return false
	}
	for i, ch := range name {
		if ch != '_' && (ch < 'A' || ch > 'Z') && (ch < 'a' || ch > 'z') && (i == 0 || ch < '0' || ch > '9') {
			return false
		}
	}
	return true
}

func (l *lowerer) lowerRunBinding(declaration *ast.Node, allowed bool) bool {
	value := declaration.Initializer()
	if value == nil || value.Kind != ast.KindCallExpression || l.contractName(value.Expression()) != "run" {
		return false
	}
	args := value.AsCallExpression().Arguments.Nodes
	if !allowed || len(args) != 1 {
		l.fail(value, "contract.run", "run requires a top-level constant initializer and one compile-time value")
		return true
	}
	l.line(declaration, l.declaredName(declaration.Name())+" :: #run "+l.expression(args[0])+";")
	return true
}

func (l *lowerer) modification(node *ast.Node) *ast.Node {
	body := node.Body().Statements()
	if len(body) == 0 || body[0].Kind != ast.KindExpressionStatement {
		return nil
	}
	call := body[0].Expression()
	if call.Kind != ast.KindCallExpression || l.contractName(call.Expression()) != "modify" {
		return nil
	}
	args := call.AsCallExpression().Arguments.Nodes
	if len(args) != 1 {
		l.fail(call, "contract.modify", "modify requires one checked predicate")
		return nil
	}
	return args[0]
}

func (l *lowerer) checkModificationBindings(node *ast.Node) {
	for _, parameter := range node.TypeParameters() {
		if !l.genericTypes[l.check.GetSymbolAtLocation(parameter.Name())] {
			l.fail(parameter, "contract.modify_inference", "native generic parameters must be inferred from a procedure parameter")
			return
		}
	}
}
