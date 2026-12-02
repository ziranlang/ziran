package main

import (
	"context"
	"fmt"
	"slices"
	"strings"

	"github.com/microsoft/TypeScript/tsc/internal/ast"
	"github.com/microsoft/TypeScript/tsc/internal/checker"
	"github.com/microsoft/TypeScript/tsc/internal/compiler"
	"github.com/microsoft/TypeScript/tsc/internal/printer"
	"github.com/microsoft/TypeScript/tsc/internal/tspath"
)

func (l *lowerer) analyzeClosureModule() {
	l.analyzeClosures(l.file)
	l.activateNumericArrays(l.file.AsNode())
	if containsClass(l.file.AsNode()) {
		l.analyzeClasses()
	}
	l.finishClosureAnalysis(l.file)
}

func discoverClosureBridges(ctx context.Context, program *compiler.Program, files []*ast.SourceFile, rewrites sourceRewrites, globals string, managed *managedProject, entryModule tspath.RootedFilePath, entryName string, cycleReachable map[tspath.RootedFilePath]bool) (map[tspath.RootedFilePath]bool, map[*ast.Node]*ast.Node, map[*ast.Node]bool, error) {
	closureFiles := make(map[tspath.RootedFilePath]bool)
	var work []tspath.RootedFilePath
	for _, file := range files {
		check, done := program.GetTypeCheckerForFile(ctx, file)
		l := lowerer{file: file, check: check, program: program, rewrites: rewrites, globals: globals, managed: managed, entryModule: entryModule, entryName: entryName}
		if cycleReachable[file.FileName()] {
			l.closureValues = slices.ContainsFunc(file.Statements.Nodes, func(node *ast.Node) bool {
				return node.Kind == ast.KindVariableStatement && node.ModifierFlags()&ast.ModifierFlagsAmbient == 0
			})
		}
		l.analyzeClosureModule()
		if l.closureValues {
			closureFiles[file.FileName()] = true
			work = append(work, file.FileName())
		}
		done()
		if l.err != nil {
			return nil, nil, nil, l.err
		}
	}
	if len(work) == 0 {
		return closureFiles, nil, nil, nil
	}
	bindings := make(map[*ast.Node]*ast.Node)
	callers := make(map[tspath.RootedFilePath][]tspath.RootedFilePath)
	for _, file := range files {
		check, done := program.GetTypeCheckerForFile(ctx, file)
		for use, decl := range runtimeImportedBindings(file, check, program.Options().VerbatimModuleSyntax.IsTrue()) {
			bindings[use] = decl
			owner := ast.GetSourceFileOfNode(decl).FileName()
			callers[owner] = append(callers[owner], file.FileName())
		}
		done()
	}
	for i := 0; i < len(work); i++ {
		for _, caller := range callers[work[i]] {
			if !closureFiles[caller] {
				closureFiles[caller] = true
				work = append(work, caller)
			}
		}
	}
	bridges := make(map[*ast.Node]bool)
	for _, file := range files {
		if closureFiles[file.FileName()] {
			continue
		}
		check, done := program.GetTypeCheckerForFile(ctx, file)
		l := lowerer{file: file, check: check, rewrites: rewrites, entryModule: entryModule, entryName: entryName}
		var visit func(*ast.Node) bool
		visit = func(node *ast.Node) bool {
			if node.Kind == ast.KindCallExpression {
				decl := authoredProcedure(check, node)
				if decl != nil && closureFiles[ast.GetSourceFileOfNode(decl).FileName()] {
					if !l.checkClosureBridge(decl, node) {
						return true
					}
					bridges[decl] = true
				}
			}
			return node.ForEachChild(visit)
		}
		visit(file.AsNode())
		done()
		if l.err != nil {
			return nil, nil, nil, l.err
		}
	}
	return closureFiles, bindings, bridges, nil
}

func runtimeImportedBindings(file *ast.SourceFile, check *checker.Checker, verbatim bool) map[*ast.Node]*ast.Node {
	bindings := make(map[*ast.Node]*ast.Node)
	namespaces := make(map[*ast.Symbol]bool)
	var referenced func(*ast.Node) bool
	for _, node := range file.Statements.Nodes {
		if node.Kind != ast.KindImportDeclaration || node.AsImportDeclaration().ImportClause == nil {
			continue
		}
		clause := node.AsImportDeclaration().ImportClause.AsImportClause()
		names := clause.NamedBindings
		if clause.IsTypeOnly() || names == nil {
			continue
		}
		if !verbatim && referenced == nil {
			resolver := check.NewEmitResolver(printer.NewEmitContext())
			resolver.MarkLinkedReferencesRecursively(file)
			referenced = resolver.IsReferencedAliasDeclaration
		}
		if names.Kind == ast.KindNamespaceImport {
			if verbatim || referenced(names) {
				namespaces[check.GetSymbolAtLocation(names.Name())] = true
			}
			continue
		}
		for _, entry := range names.Elements() {
			if entry.IsTypeOnly() || !verbatim && !referenced(entry) {
				continue
			}
			if decl := exportedVariable(check, check.GetSymbolAtLocation(entry.Name())); decl != nil {
				bindings[entry] = decl
			}
		}
	}
	if len(namespaces) != 0 {
		var visit ast.Visitor
		visit = func(node *ast.Node) bool {
			var name *ast.Node
			switch node.Kind {
			case ast.KindPropertyAccessExpression:
				name = node.Name()
			case ast.KindElementAccessExpression:
				access := node.AsElementAccessExpression()
				if access.ArgumentExpression.Kind == ast.KindStringLiteral {
					name = access.ArgumentExpression
				}
			}
			if name != nil {
				base := unwrapParens(node.Expression())
				if base.Kind == ast.KindIdentifier && namespaces[check.GetSymbolAtLocation(base)] {
					if decl := exportedVariable(check, check.GetSymbolAtLocation(name)); decl != nil {
						bindings[node] = decl
					}
				}
			}
			return node.ForEachChild(visit)
		}
		file.ForEachChild(visit)
	}
	return bindings
}

func exportedVariable(check *checker.Checker, symbol *ast.Symbol) *ast.Node {
	if symbol != nil && symbol.Flags()&ast.SymbolFlagsAlias != 0 {
		symbol = check.GetAliasedSymbol(symbol)
	}
	if symbol == nil {
		return nil
	}
	decl := symbol.ValueDeclaration()
	if decl == nil || decl.Kind != ast.KindVariableDeclaration || decl.Parent == nil || decl.Parent.Parent == nil {
		return nil
	}
	statement := decl.Parent.Parent
	if statement.Kind != ast.KindVariableStatement || statement.ModifierFlags()&ast.ModifierFlagsAmbient != 0 ||
		ast.GetCombinedModifierFlags(statement)&ast.ModifierFlagsExport == 0 || ast.GetSourceFileOfNode(statement).IsDeclarationFile {
		return nil
	}
	return decl
}

func (l *lowerer) importedClosureBinding(use *ast.Node) *ast.Node {
	decl := l.core.plan.bindings[use]
	if decl != nil && l.core.plan.closures[ast.GetSourceFileOfNode(decl).FileName()] {
		return decl
	}
	return nil
}

func importedBindingCell(alias, name string, decl *ast.Node) *bindingCell {
	return &bindingCell{
		cell: true, variable: alias + ".__ts_binding_" + name + "()",
		moduleLexical: decl.Parent.Flags&(ast.NodeFlagsLet|ast.NodeFlagsConst) != 0,
	}
}

func (l *lowerer) namespaceClosureBinding(node *ast.Node) *bindingCell {
	if !l.closureValues || l.core.plan == nil {
		return nil
	}
	decl := l.importedClosureBinding(node)
	if decl == nil {
		return nil
	}
	base := unwrapParens(node.Expression())
	return importedBindingCell(l.imports[l.check.GetSymbolAtLocation(base)], l.name(decl.Name()), decl)
}

func (l *lowerer) sharedClosureProcedure(call *ast.Node) *ast.Node {
	if !l.closureValues || l.core.plan == nil || !l.closureImportedCallee(call.Expression()) {
		return nil
	}
	decl := authoredProcedure(l.check, call)
	if decl != nil && l.core.plan.closures[ast.GetSourceFileOfNode(decl).FileName()] {
		return decl
	}
	return nil
}

func (l *lowerer) sharedClosureCall(call, decl *ast.Node, keepTag bool) string {
	if decl.Name() != nil && ast.GetSourceFileOfNode(decl).FileName() == l.entryModule && decl.Name().Text() == l.entryName {
		return l.fail(call, "closure.cross_module_entry", "a managed program entry cannot be called from another module")
	}
	entry := l.expression(unwrapParens(call.Expression()))
	return l.closureCall(call, closureDispatch{entry: entry, receiver: l.closureDispatchReceiver()}, keepTag)
}

func (l *lowerer) checkClosureBridge(decl, call *ast.Node) bool {
	if decl.Name() != nil && ast.GetSourceFileOfNode(decl).FileName() == l.entryModule && decl.Name().Text() == l.entryName {
		l.fail(call, "closure.cross_module_entry", "a managed program entry cannot be called from another module")
		return false
	}
	valid := decl.Name() != nil && len(decl.TypeParameters()) == 0 &&
		ast.GetCombinedModifierFlags(decl)&ast.ModifierFlagsExport != 0
	for _, parameter := range decl.Parameters() {
		binding := parameter.AsParameterDeclaration()
		if binding.DotDotDotToken != nil || binding.QuestionToken != nil || parameter.Initializer() != nil ||
			closureBridgeType(l.check.GetTypeAtLocation(parameter)) == "" {
			valid = false
		}
	}
	result := l.check.GetReturnTypeOfSignature(l.check.GetResolvedSignature(call))
	if !valid || result.Flags()&checker.TypeFlagsVoid == 0 && closureBridgeType(result) == "" {
		l.fail(call, "closure.cross_module_signature", "a plain caller can call exported closures with required number, boolean or undefined parameters and a scalar or void result")
		return false
	}
	return true
}

func closureBridgeType(typ *checker.Type) string {
	switch kinds := scalarKinds(typ); kinds {
	case scalarNumber:
		return "float64"
	case scalarBoolean:
		return "bool"
	default:
		if kinds != 0 && kinds & ^(scalarNumber|scalarBoolean|scalarUndefined) == 0 {
			return "Value"
		}
		return ""
	}
}

func (l *lowerer) closureBridgeCallee(decl *ast.Node, callee string) string {
	dot := strings.LastIndexByte(callee, '.') + 1
	return callee[:dot] + "__ts_bridge_" + l.name(decl.Name())
}

func (l *lowerer) emitClosureBridge(plan *closurePlan, name string) {
	decl := plan.node
	if len(plan.fields) != 0 {
		l.fail(decl, "closure.cross_module_environment", "exported closure captures need shared module initialization")
		return
	}
	parameters := []string{"__ts_output: *" + l.scalarOperation("Completion")}
	var arguments []string
	for index, parameter := range decl.Parameters() {
		typ := l.check.GetTypeAtLocation(parameter)
		name := fmt.Sprintf("__ts_arg_%d", index)
		storage, value := closureBridgeType(typ), name
		switch storage {
		case "bool":
			value = l.scalarOperation("Boolean") + "(" + name + ")"
		case "float64":
			value = l.scalarOperation("Number") + "(" + name + ")"
		case "Value":
			storage = l.scalarOperation(storage)
		}
		parameters = append(parameters, name+": "+storage)
		arguments = append(arguments, value)
	}
	result := l.check.GetReturnTypeOfSignature(l.check.GetSignatureFromDeclaration(decl))
	var resultType, returnValue string
	switch closureBridgeType(result) {
	case "float64":
		resultType, returnValue = " -> float64", "__ts_output.value.number"
	case "bool":
		resultType, returnValue = " -> bool", "__ts_output.value.number != 0.0"
	case "Value":
		resultType, returnValue = " -> "+l.scalarOperation("Value"), "__ts_output.value"
	}
	span := l.span(decl)
	var lines []emittedLine
	emit := func(text string) { lines = append(lines, emittedLine{span, text}) }
	emit("__ts_bridge_" + name + " :: (" + strings.Join(parameters, ", ") + ")" + resultType + " {")
	frame := "receiver = " + l.scalarOperation("Undefined") + "()"
	if len(arguments) != 0 {
		count := fmt.Sprint(len(arguments))
		emit("__ts_args: [" + count + "]" + l.scalarOperation("Value") + " = .[" + strings.Join(arguments, ", ") + "]")
		frame += ", arguments = *__ts_args[0], argumentCount = " + count
	}
	emit("__ts_call := " + l.scalarOperation("CallFrame") + ".{" + frame + "}")
	emit(name + "(EnsureRealm(), *__ts_call, __ts_output)")
	message := fmt.Sprintf("%s:%d:%d: ts2zi.closure.cross_module_completion: a reference-backed exception requires a shared execution context", span.Path, span.Line, span.Column)
	emit("if __ts_output.kind == .Throw && __ts_output.value.reference != null { __ts_bridge_process.Fail(" + quoteZiran(message) + ", 1) }")
	if returnValue != "" {
		emit("return " + returnValue)
	}
	emit("}")
	l.aliases = append(l.aliases, emittedAlias{lines, true})
}
