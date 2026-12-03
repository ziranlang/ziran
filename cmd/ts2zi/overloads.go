package main

import (
	"fmt"
	"strings"

	"github.com/microsoft/TypeScript/tsc/internal/ast"
)

type scalarOverload struct {
	procedure *ast.Node
	name      string
	scope     string
	result    string
}

func (l *lowerer) collectScalarOverloads() {
	l.scalarOverloads = l.scalarOverloadDeclarations(l.file.AsNode())
	if len(l.scalarOverloads) == 0 {
		return
	}
	counts := make(map[string]int)
	for _, procedure := range l.file.Statements.Nodes {
		if member, ok := l.scalarOverloads[procedure]; ok {
			counts[member.name]++
			expected := fmt.Sprintf("%s__overload_%d", member.name, counts[member.name])
			if procedure.Name().Text() != expected {
				l.fail(procedure.Name(), "contract.scalar_overload", "expected native overload member "+expected+" in declaration order")
				return
			}
			if _, exported := l.programExports[procedure]; exported {
				l.fail(procedure, "contract.scalar_overload", "an overload member cannot have a ProgramExport descriptor")
				return
			}
		}
	}
	for _, procedure := range l.file.Statements.Nodes {
		if member, ok := l.scalarOverloads[procedure]; ok && counts[member.name] < 2 {
			l.fail(procedure, "contract.scalar_overload", "a native overload requires at least two declarations")
			return
		}
		if procedure.Kind == ast.KindFunctionDeclaration && procedure.Name() != nil && counts[procedure.Name().Text()] > 0 {
			l.fail(procedure, "contract.scalar_overload", "a procedure cannot share the name of a native overload group")
			return
		}
	}
}

func (l *lowerer) scalarOverloadDeclarations(file *ast.Node) map[*ast.Node]scalarOverload {
	var overloads map[*ast.Node]scalarOverload
	for _, node := range file.Statements() {
		if node.Kind != ast.KindVariableStatement {
			continue
		}
		for _, decl := range node.AsVariableStatement().DeclarationList.AsVariableDeclarationList().Declarations.Nodes {
			if !l.contractType(decl.Type(), "ScalarOverload") {
				continue
			}
			member, ok := l.readScalarOverload(decl)
			if !ok {
				return nil
			}
			if _, duplicate := overloads[member.procedure]; duplicate {
				l.fail(decl, "contract.scalar_overload", "a procedure can have only one ScalarOverload descriptor")
				return nil
			}
			if overloads == nil {
				overloads = make(map[*ast.Node]scalarOverload)
			}
			overloads[member.procedure] = member
		}
	}
	return overloads
}

func (l *lowerer) readScalarOverload(decl *ast.Node) (scalarOverload, bool) {
	invalid := func(node *ast.Node, message string) (scalarOverload, bool) {
		l.fail(node, "contract.scalar_overload", message)
		return scalarOverload{}, false
	}
	list := decl.Parent
	statement := list.Parent
	if list.Flags&ast.NodeFlagsConst == 0 || statement.ModifierFlags()&ast.ModifierFlagsAmbient == 0 || statement.Parent.Kind != ast.KindSourceFile {
		return invalid(decl, "ScalarOverload requires a module-scope ambient constant")
	}
	args := decl.Type().TypeArguments()
	if len(args) != 3 || args[0].Kind != ast.KindTypeQuery || args[1].Kind != ast.KindLiteralType || args[2].Kind != ast.KindLiteralType {
		return invalid(decl, "ScalarOverload requires typeof a scalar procedure, its native name and its scope")
	}
	name, scope := args[1].AsLiteralTypeNode().Literal, args[2].AsLiteralTypeNode().Literal
	if name.Kind != ast.KindStringLiteral || !compileSymbol(name.Text()) || strings.HasPrefix(name.Text(), "__ts_") || strings.HasPrefix(name.Text(), "__tsx_") {
		return invalid(name, "the overload name must be a native identifier string literal")
	}
	if scope.Kind != ast.KindStringLiteral {
		return invalid(scope, "the overload scope must be file, module, package or export")
	}
	switch scope.Text() {
	case "file", "module", "package", "export":
	default:
		return invalid(scope, "the overload scope must be file, module, package or export")
	}
	query := args[0].AsTypeQueryNode().ExprName
	procedure := l.declarationForName(query)
	if procedure == nil || procedure.Kind != ast.KindFunctionDeclaration || procedure.Body() == nil || procedure.Parent != statement.Parent || len(procedure.TypeParameters()) != 0 || len(procedure.Parameters()) != 1 || procedure.AsFunctionDeclaration().AsteriskToken != nil || procedure.ModifierFlags()&ast.ModifierFlagsAsync != 0 {
		return invalid(query, "the overload member must be a local non-generic procedure with one scalar parameter")
	}
	param := procedure.Parameters()[0].AsParameterDeclaration()
	if param.Name().Kind != ast.KindIdentifier || param.Name().Text() == "this" || param.Type == nil || param.Initializer != nil || param.QuestionToken != nil || param.DotDotDotToken != nil || !l.nativeScalarConstraint(param.Type) || param.Type.Kind == ast.KindBigIntKeyword {
		return invalid(procedure.Parameters()[0], "the overload parameter requires an explicit native scalar type and no default")
	}
	result := procedure.Type()
	if result == nil || result.Kind != ast.KindVoidKeyword && (!l.nativeScalarConstraint(result) || result.Kind == ast.KindBigIntKeyword) {
		return invalid(procedure, "the overload result requires an explicit native scalar or void type")
	}
	exported := scope.Text() == "export" || scope.Text() == "package"
	if exported != (statement.ModifierFlags()&ast.ModifierFlagsExport != 0) || exported != (procedure.ModifierFlags()&ast.ModifierFlagsExport != 0) {
		return invalid(scope, "the overload procedure and descriptor must have the declared visibility")
	}
	return scalarOverload{procedure, name.Text(), scope.Text(), l.typeNode(result)}, l.err == nil
}

func (l *lowerer) lowerScalarOverloadCall(node *ast.Node) string {
	args := node.Arguments()
	if len(args) != 2 || len(node.TypeArguments()) != 0 || args[0].Kind != ast.KindArrayLiteralExpression {
		return l.fail(node, "contract.overload_call", "nativeOverload requires an array of ScalarOverload declarations and one argument")
	}
	members := args[0].AsArrayLiteralExpression().Elements.Nodes
	if len(members) == 0 {
		return l.fail(args[0], "contract.overload_call", "nativeOverload requires at least one overload member")
	}
	seen := make(map[*ast.Node]bool)
	procedures := make([]*ast.Node, 0, len(members))
	var target, result, group string
	var owner *ast.Node
	for _, item := range members {
		var binding, importName *ast.Node
		var prefix string
		switch item.Kind {
		case ast.KindIdentifier:
			binding = item
			ref := l.reference(item)
			if dot := strings.LastIndexByte(ref, '.'); dot >= 0 {
				prefix = ref[:dot+1]
				importName = item
			}
		case ast.KindPropertyAccessExpression:
			binding = item.Name()
			importName = item.Expression()
			alias := l.imports[l.check.GetSymbolAtLocation(importName)]
			if alias == "" || strings.Contains(alias, ".") || item.Flags&ast.NodeFlagsOptionalChain != 0 {
				return l.fail(item, "contract.overload_call", "an imported overload member must use its module namespace")
			}
			prefix = alias + "."
		default:
			return l.fail(item, "contract.overload_call", "expected a reference to a ScalarOverload declaration")
		}
		decl := l.declarationForName(binding)
		if decl == nil || decl.Kind != ast.KindVariableDeclaration || !l.contractType(decl.Type(), "ScalarOverload") {
			return l.fail(item, "contract.overload_call", "expected a reference to a ScalarOverload declaration")
		}
		member, ok := l.readScalarOverload(decl)
		if !ok {
			return ""
		}
		if seen[member.procedure] {
			return l.fail(item, "contract.overload_call", "an overload member can appear only once")
		}
		if !l.directScalarOverloadReference(importName, member.procedure.Parent) {
			return l.fail(item, "contract.overload_call", "an overload member must reference its declaring module directly")
		}
		seen[member.procedure] = true
		procedures = append(procedures, member.procedure)
		if target == "" {
			target, result, group, owner = prefix+member.name, member.result, member.name, member.procedure.Parent
		} else if target != prefix+member.name || owner != member.procedure.Parent || result != member.result {
			return l.fail(item, "contract.overload_call", "symbolic overload members must share a native declaration group and result type")
		}
	}
	if !l.completeScalarOverload(owner, group, procedures) {
		return l.fail(args[0], "contract.overload_call", "nativeOverload requires the complete visible group in declaration order")
	}
	return target + "(" + l.expression(args[1]) + ")"
}

func (l *lowerer) directScalarOverloadReference(name, owner *ast.Node) bool {
	if name == nil {
		return owner == l.file.AsNode()
	}
	symbol := l.check.GetSymbolAtLocation(name)
	if symbol == nil || len(symbol.Declarations()) != 1 {
		return false
	}
	for node := symbol.Declarations()[0]; node != nil; node = node.Parent {
		if node.Kind == ast.KindImportDeclaration {
			resolution := l.program.GetResolvedModuleFromModuleSpecifier(l.file, node.AsImportDeclaration().ModuleSpecifier)
			return resolution.IsResolved() && resolution.ResolvedFileName == ast.GetSourceFileOfNode(owner).FileName()
		}
	}
	return false
}

func (l *lowerer) completeScalarOverload(owner *ast.Node, group string, procedures []*ast.Node) bool {
	local := owner == l.file.AsNode()
	overloads := l.scalarOverloads
	if !local {
		overloads = l.scalarOverloadDeclarations(owner)
	}
	for _, procedure := range owner.Statements() {
		member, ok := overloads[procedure]
		// Converted modules share one staged package. File and module scopes
		// still exclude imported members from native overload lookup.
		if !ok || member.name != group || !local && member.scope != "export" && member.scope != "package" {
			continue
		}
		if len(procedures) == 0 || procedures[0] != procedure {
			return false
		}
		procedures = procedures[1:]
	}
	return len(procedures) == 0
}
