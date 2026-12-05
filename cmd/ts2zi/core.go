package main

import (
	"context"
	"fmt"
	"slices"
	"strings"

	"github.com/microsoft/TypeScript/tsc/internal/ast"
	"github.com/microsoft/TypeScript/tsc/internal/astnav"
	"github.com/microsoft/TypeScript/tsc/internal/compiler"
	"github.com/microsoft/TypeScript/tsc/internal/printer"
	"github.com/microsoft/TypeScript/tsc/internal/tspath"
)

type coreState struct {
	pending string
	labels  map[string]int
	plan    *modulePlan
	ordered bool
	work    []emittedLine
	abrupt  bool
	deps    []string
}

func moduleWork(node *ast.Node) bool {
	switch node.Kind {
	case ast.KindExpressionStatement, ast.KindIfStatement, ast.KindForStatement, ast.KindWhileStatement,
		ast.KindDoStatement, ast.KindLabeledStatement, ast.KindBlock, ast.KindForOfStatement,
		ast.KindTryStatement, ast.KindThrowStatement:
		return true
	}
	return false
}

func (l *lowerer) beginCore(file *ast.SourceFile) {
	l.core.ordered = l.core.plan.runs[file.FileName()]
}

func staticInitializer(value *ast.Node) bool {
	return nativeNumericConstant(value)
}

func moduleInitializes(file *ast.SourceFile, closures, nativeText bool) bool {
	// Closure environments and function identities need preparation even when
	// the module contains only function declarations.
	if closures {
		return true
	}
	for _, node := range file.Statements.Nodes {
		if moduleWork(node) {
			return true
		}
		if nativeText || node.Kind != ast.KindVariableStatement || node.ModifierFlags()&ast.ModifierFlagsAmbient != 0 {
			continue
		}
		list := node.AsVariableStatement().DeclarationList
		for _, decl := range list.AsVariableDeclarationList().Declarations.Nodes {
			if value := decl.Initializer(); value != nil && !staticInitializer(value) {
				return true
			}
		}
	}
	return false
}

type modulePlan struct {
	cycleReachable map[tspath.RootedFilePath]bool
	tdzSeen        map[*ast.Node]bool
	tdzNodes       []*ast.Node
	runs           map[tspath.RootedFilePath]bool
	closures       map[tspath.RootedFilePath]bool
	bindings       map[*ast.Node]*ast.Node
	imports        map[*ast.Node]tspath.RootedFilePath
	entry          tspath.RootedFilePath
}

func planModules(ctx context.Context, program *compiler.Program, files []*ast.SourceFile, paths map[tspath.RootedFilePath]string) *modulePlan {
	plan := &modulePlan{runs: make(map[tspath.RootedFilePath]bool), imports: make(map[*ast.Node]tspath.RootedFilePath), tdzSeen: make(map[*ast.Node]bool)}
	dependencies := make(map[tspath.RootedFilePath][]tspath.RootedFilePath)
	for _, file := range files {
		c, done := program.GetTypeCheckerForFile(ctx, file)
		resolver := c.NewEmitResolver(printer.NewEmitContext())
		verbatim := program.Options().VerbatimModuleSyntax.IsTrue()
		if !verbatim {
			resolver.MarkLinkedReferencesRecursively(file)
		}
		for _, node := range file.Statements.Nodes {
			if node.Kind != ast.KindImportDeclaration {
				continue
			}
			decl := node.AsImportDeclaration()
			resolved := program.GetResolvedModuleFromModuleSpecifier(file, decl.ModuleSpecifier)
			if !resolved.IsResolved() || paths[resolved.ResolvedFileName] == "" || !runtimeImport(decl, verbatim, resolver.IsReferencedAliasDeclaration) {
				continue
			}
			plan.imports[node] = resolved.ResolvedFileName
			dependencies[file.FileName()] = append(dependencies[file.FileName()], resolved.ResolvedFileName)
		}
		done()
	}
	plan.cycleReachable = cycleDependencies(files, dependencies)
	return plan
}

func cycleDependencies(files []*ast.SourceFile, dependencies map[tspath.RootedFilePath][]tspath.RootedFilePath) map[tspath.RootedFilePath]bool {
	index := make(map[tspath.RootedFilePath]int)
	active := make(map[tspath.RootedFilePath]bool)
	var stack, cycles []tspath.RootedFilePath
	next := 0
	var visit func(tspath.RootedFilePath) int
	visit = func(path tspath.RootedFilePath) int {
		next++
		index[path] = next
		low := next
		active[path] = true
		stack = append(stack, path)
		for _, dep := range dependencies[path] {
			if index[dep] == 0 {
				low = min(low, visit(dep))
			} else if active[dep] {
				low = min(low, index[dep])
			}
		}
		if low == index[path] {
			start := len(stack) - 1
			for stack[start] != path {
				start--
			}
			component := stack[start:]
			if len(component) > 1 || slices.Contains(dependencies[path], path) {
				cycles = append(cycles, component...)
			}
			for _, member := range component {
				delete(active, member)
			}
			stack = stack[:start]
		}
		return low
	}
	for _, file := range files {
		if index[file.FileName()] == 0 {
			visit(file.FileName())
		}
	}
	affected := make(map[tspath.RootedFilePath]bool)
	for _, path := range cycles {
		affected[path] = true
	}
	for i := 0; i < len(cycles); i++ {
		for _, dep := range dependencies[cycles[i]] {
			if !affected[dep] {
				affected[dep] = true
				cycles = append(cycles, dep)
			}
		}
	}
	return affected
}

func (plan *modulePlan) orderModules(files []*ast.SourceFile, nativeText bool) {
	callers := make(map[tspath.RootedFilePath][]tspath.RootedFilePath)
	var work []tspath.RootedFilePath
	for _, file := range files {
		path := file.FileName()
		if moduleInitializes(file, plan.closures[path], nativeText) {
			plan.runs[path] = true
			work = append(work, path)
		}
		for _, node := range file.Statements.Nodes {
			if target := plan.imports[node]; target != "" {
				callers[target] = append(callers[target], path)
			}
		}
	}
	for i := 0; i < len(work); i++ {
		for _, caller := range callers[work[i]] {
			if !plan.runs[caller] {
				plan.runs[caller] = true
				work = append(work, caller)
			}
		}
	}
}

func (l *lowerer) checkNativeCycle() {
	for _, node := range l.file.Statements.Nodes {
		if node.Kind != ast.KindVariableStatement || node.ModifierFlags()&ast.ModifierFlagsAmbient != 0 {
			continue
		}
		list := node.AsVariableStatement().DeclarationList.AsVariableDeclarationList()
		for _, decl := range list.Declarations.Nodes {
			if value := decl.Initializer(); value != nil && value.Kind == ast.KindCallExpression && l.contractName(value.Expression()) == "run" {
				continue
			}
			l.fail(decl.Name(), "module.native_cycle", "cyclic evaluation of native module storage requires binding initialization tracking")
			return
		}
	}
}

func runtimeImport(decl *ast.ImportDeclaration, verbatim bool, referenced func(*ast.Node) bool) bool {
	if decl.ImportClause == nil {
		return true
	}
	clause := decl.ImportClause.AsImportClause()
	if clause.IsTypeOnly() {
		return false
	}
	if verbatim || (clause.Name() != nil && referenced(decl.ImportClause)) {
		return true
	}
	bindings := clause.NamedBindings
	if bindings == nil {
		return false
	}
	if bindings.Kind == ast.KindNamespaceImport {
		return referenced(bindings)
	}
	for _, binding := range bindings.Elements() {
		if !binding.IsTypeOnly() && referenced(binding) {
			return true
		}
	}
	return false
}

func (l *lowerer) noteModuleDependency(node *ast.Node, alias string) {
	if l.core.plan.runs[l.core.plan.imports[node]] {
		l.core.deps = append(l.core.deps, alias)
	}
}

func (l *lowerer) coreDeclaration(node *ast.Node) bool {
	switch {
	case node.Kind == ast.KindFunctionDeclaration:
		return node.AsFunctionDeclaration().Body == nil
	case moduleWork(node):
		l.moduleStatement(node)
		return true
	case node.Kind == ast.KindVariableStatement && l.core.ordered && !l.closureValues:
		return l.moduleVariables(node)
	}
	return false
}

func (l *lowerer) inModuleBody(node *ast.Node, f func()) {
	if l.core.abrupt {
		return
	}
	previous, steps, frame := l.body, l.steps, l.frame
	var lines []emittedLine
	l.body, l.steps = &lines, nil
	l.line(node, "{")
	if l.managed != nil || l.closureValues {
		l.frame = &managedFrame{bindings: make(map[*ast.Symbol]int)}
	}
	if l.closureValues {
		l.line(node, "__ts_completion: __ts_values.Completion")
	}
	l.beginModuleHandler(node)
	f()
	if (l.managed != nil || l.closureValues) && l.frame.slots != 0 {
		span := l.span(node)
		lines = append(lines, emittedLine{span, fmt.Sprintf("__ts_frame := __ts_objects.OpenProcedureFrame(__ts_execution, %d)", l.frame.slots)})
		lines = append(lines, emittedLine{span, "defer __ts_objects.CloseValueFrame(__ts_execution, __ts_frame)"})
	}
	l.endHandler(node)
	l.line(node, "}")
	l.body, l.steps, l.frame = previous, steps, frame
	l.core.work = append(l.core.work, lines...)
}

func (l *lowerer) moduleStatement(node *ast.Node) {
	if l.core.abrupt || !l.closureValues && l.moduleCallsBeforeBinding(node) {
		return
	}
	l.startLocalBindings()
	l.inModuleBody(node, func() { l.statement(node) })
	l.core.abrupt = !completesNormally(node)
}

func (l *lowerer) moduleVariables(node *ast.Node) bool {
	list := node.AsVariableStatement().DeclarationList
	if !l.varScope(list) {
		return true
	}
	constant := list.Flags&ast.NodeFlagsConst != 0
	scoped := l.scopeOf(node)
	var assigned []*ast.Node
	for _, decl := range list.AsVariableDeclarationList().Declarations.Nodes {
		if decl.Name().Kind != ast.KindIdentifier {
			l.fail(decl, "lower.module_destructuring", "ordered module initialization requires identifier bindings")
			return true
		}
		if l.managedValueType(l.declaredType(l.check.GetSymbolOfDeclaration(decl))) {
			l.fail(decl, "managed.module_initialization", "managed module bindings require rooted global storage")
			return true
		}
		value := decl.Initializer()
		switch {
		case value != nil && value.Kind == ast.KindCallExpression && l.contractName(value.Expression()) == "run":
			l.line(decl, scoped)
			l.lowerRunBinding(decl, constant)
		case value != nil && constant && decl.Type() == nil && staticInitializer(value):
			l.line(decl, scoped)
			l.line(decl, l.declaredName(decl.Name())+" :: "+l.expression(value)+";")
		case l.nativeZeroCall(value) && decl.Type() != nil:
			l.line(decl, scoped)
			l.uninitializedBinding(decl, true)
		case value != nil && decl.Type() != nil && l.globals != "" && literalInitializer(value):
			l.line(decl, scoped)
			typ := l.typeNode(decl.Type())
			if strings.HasPrefix(typ, "[") {
				l.declaredArray = value
			}
			l.line(decl, l.declaredName(decl.Name())+": "+typ+" = "+l.valueFor(value, l.declaredType(l.check.GetSymbolOfDeclaration(decl)))+";")
			l.declaredArray = nil
		default:
			l.line(decl, scoped)
			l.uninitializedBinding(decl, true)
			if value != nil && !l.moduleCallsBeforeBinding(value) {
				assigned = append(assigned, decl)
			}
		}
	}
	l.startLocalBindings()
	for _, decl := range assigned {
		l.inModuleBody(decl, func() {
			l.stageExpression(decl.Initializer())
			expected := l.declaredType(l.check.GetSymbolOfDeclaration(decl))
			l.line(decl, l.declaredName(decl.Name())+" = "+l.valueFor(decl.Initializer(), expected))
		})
	}
	return true
}

func (l *lowerer) scopeOf(node *ast.Node) string {
	if ast.GetCombinedModifierFlags(node)&ast.ModifierFlagsExport != 0 {
		return "#scope_export"
	}
	return "#scope_file"
}

func (l *lowerer) moduleCallsBeforeBinding(node *ast.Node) bool {
	for _, statement := range l.file.Statements.Nodes {
		if statement.End() < node.End() || statement.Kind != ast.KindVariableStatement {
			continue
		}
		list := statement.AsVariableStatement().DeclarationList
		if list.Flags&(ast.NodeFlagsLet|ast.NodeFlagsConst) == 0 {
			continue
		}
		for _, binding := range list.AsVariableDeclarationList().Declarations.Nodes {
			if binding.Pos() < node.End() {
				continue
			}
			if hasModuleCall(node) {
				l.fail(node, "lower.module_tdz", "a top-level call before a later let or const needs per-binding initialization tracking")
				return true
			}
			return false
		}
	}
	return false
}

func hasModuleCall(node *ast.Node) bool {
	if ast.IsFunctionLike(node) {
		return false
	}
	return node.Kind == ast.KindCallExpression || node.Kind == ast.KindNewExpression || node.ForEachChild(hasModuleCall)
}

func (l *lowerer) guardModuleEntry(node *ast.Node, context string) {
	selectedClosure := l.closureEntryModule() && node.Name() != nil && l.declaredName(node.Name()) == l.entryName
	if l.core.ordered && l.core.plan.entry == l.file.FileName() && (l.exceptions.entries[node] || selectedClosure) {
		if l.managed == nil {
			context = ""
		}
		l.line(node, "if __ts_module_state == .Unlinked { unused __ts_module_boot("+context+") }")
	}
}

func (l *lowerer) finishCore(file *ast.SourceFile) {
	if l.err != nil || !l.core.ordered {
		return
	}
	span := l.span(file.AsNode())
	emit := func(text string) {
		l.writeLine(emittedLine{span, text})
	}
	completion := l.scalarOperation("Completion")
	stateParameters := "__ts_output: *" + completion
	stateArguments := "__ts_output"
	bootParameter, bootArgument := "", ""
	if l.managed != nil {
		context := "__ts_execution: *" + l.scalarOperation("Context")
		stateParameters += ", " + context
		stateArguments += ", __ts_execution"
		if l.core.plan.entry != "" {
			bootParameter, bootArgument = context, ", __ts_execution"
		} else {
			bootArgument = ", *__ts_session.context"
		}
	}
	emit("#scope_file")
	emit("__ts_ModuleState :: enum s32 { Unlinked; Linked; Evaluating; Evaluated; Failed; }")
	emit("__ts_module_state: __ts_ModuleState;")
	if len(l.core.work) > 0 {
		parameters := stateParameters
		if l.closureValues {
			parameters = "__ts_output: *" + completion
		}
		emit("__ts_module_init :: (" + parameters + ") -> s32 {")
		if l.closureValues {
			emit("__ts_execution := EnsureRealm()")
		}
		for _, line := range l.core.work {
			l.writeLine(line)
		}
		if !l.core.abrupt {
			emit("return 0")
		}
		emit("}")
	}
	emit("#scope_export")
	emit("__ts_module_link :: () -> s32 {")
	emit("if __ts_module_state == .Failed { return 1 }")
	emit("if __ts_module_state != .Unlinked { return 0 }")
	emit("__ts_module_state = .Linked")
	fail := func(condition string) {
		emit("if " + condition + " {")
		emit("__ts_module_state = .Failed")
		emit("return 1")
		emit("}")
	}
	if l.closureValues {
		fail("!__ts_prepare_module()")
	}
	for _, alias := range l.core.deps {
		fail(alias + ".__ts_module_link() != 0")
	}
	emit("return 0")
	emit("}")
	emit("__ts_module_run :: (" + stateParameters + ") -> s32 {")
	emit("if __ts_module_state == .Evaluating || __ts_module_state == .Evaluated { return 0 }")
	emit("if __ts_module_state != .Linked { return 1 }")
	emit("__ts_module_state = .Evaluating")
	for _, alias := range l.core.deps {
		fail(alias + ".__ts_module_run(" + stateArguments + ") != 0")
	}
	if len(l.core.work) > 0 {
		arguments := stateArguments
		if l.closureValues {
			arguments = "__ts_output"
		}
		fail("__ts_module_init(" + arguments + ") != 0")
	}
	emit("__ts_module_state = .Evaluated")
	emit("return 0")
	emit("}")
	if l.core.plan.entry != "" && l.core.plan.entry != file.FileName() {
		return
	}
	emit("#scope_module")
	emit("__ts_module_process :: #import \"std/guest_process\";")
	emit("#scope_file")
	emit("__ts_module_boot :: (" + bootParameter + ") -> s32 {")
	if l.managed != nil && l.core.plan.entry == "" {
		emit("__ts_session: __ts_objects.Session")
		emit("__ts_objects.BeginSession(*__ts_session)")
		emit("defer __ts_objects.EndSession(*__ts_session)")
	}
	emit("__ts_output: " + completion)
	emit("if __ts_module_link() != 0 || __ts_module_run(*__ts_output" + bootArgument + ") != 0 {")
	l.output.bootLine = len(l.output.Lines)
	l.output.bootByte = l.text.Len()
	emit("__ts_module_process.Fail(\"ts2zi.module.initialization: failed\", 1)")
	emit("}")
	emit("return 0")
	emit("}")
	if l.core.plan.entry == "" {
		emit("__ts_boot: s32 = __ts_module_boot();")
	}
}

func (plan *modulePlan) addDiagnostics(modules []moduleOutput, exceptions *exceptionProject, rewrites sourceRewrites) {
	var lines []string
	diagnostic := func(node *ast.Node, reason string) {
		origin := ast.GetSourceFileOfNode(node)
		site := rewrites.span(origin, astnav.GetStartOfNode(node, origin, false), node.End())
		message := fmt.Sprintf("%s:%d:%d: ts2zi.module.initialization: %s", site.Path, site.Line, site.Column, reason)
		lines = append(lines, fmt.Sprintf("if __ts_output.kind == .Throw && __ts_output.site.moduleIndex == %d && __ts_output.site.start == %d && __ts_output.site.end == %d { __ts_module_process.Fail(%s, 1) }", exceptions.modules[origin.FileName()], site.Start, site.End, quoteZiran(message)))
	}
	for _, thrown := range exceptions.throws {
		diagnostic(thrown, "uncaught throw")
	}
	for _, node := range plan.tdzNodes {
		diagnostic(node, "ReferenceError: binding is in its temporal dead zone")
	}
	if len(lines) == 0 {
		return
	}
	text := strings.Join(lines, "\n") + "\n"
	for i := range modules {
		module := &modules[i]
		if module.bootLine == 0 {
			continue
		}
		module.text = module.text[:module.bootByte] + text + module.text[module.bootByte:]
		spans := slices.Repeat([]sourceSpan{module.Lines[module.bootLine-1]}, len(lines))
		module.Lines = slices.Insert(module.Lines, module.bootLine, spans...)
	}
}

func (l *lowerer) nativeFinally(node *ast.Node) {
	if l.globals == "" {
		l.unsupported(node, "try_statement")
		return
	}
	statement := node.AsTryStatement()
	if statement.CatchClause != nil || statement.FinallyBlock == nil {
		l.fail(node, "native.try_catch", "native cleanup requires try and finally without catch")
		return
	}
	var abrupt *ast.Node
	var visit func(*ast.Node) bool
	visit = func(child *ast.Node) bool {
		if ast.IsFunctionLike(child) {
			return false
		}
		switch child.Kind {
		case ast.KindReturnStatement, ast.KindThrowStatement, ast.KindBreakStatement, ast.KindContinueStatement:
			abrupt = child
			return true
		}
		return child.ForEachChild(visit)
	}
	if visit(statement.FinallyBlock) {
		l.fail(abrupt, "native.finally_completion", "native cleanup requires a finally block without an abrupt completion")
		return
	}
	l.line(node, "{")
	l.line(statement.FinallyBlock, "defer {")
	l.blockContents(statement.FinallyBlock)
	l.line(statement.FinallyBlock, "}")
	l.statement(statement.TryBlock)
	l.line(node, "}")
}

func (l *lowerer) coreStatement(node *ast.Node) bool {
	switch node.Kind {
	case ast.KindFunctionDeclaration:
		if node.AsFunctionDeclaration().Body == nil {
			return true
		}
		prior := l.used
		l.function(node)
		l.used = prior
		return true
	case ast.KindDoStatement:
		s := node.AsDoStatement()
		label := l.core.pending
		exit := "break"
		if label != "" {
			exit += " " + label
		}
		l.line(node, "while "+l.loopLabel()+"true {")
		step := loopStep{text: "if !(" + l.condition(s.Expression) + ") { " + exit + " }"}
		l.loopBody(s.Statement, step)
		l.emitLoopStep(step, node)
		l.line(node, "}")
		return true
	case ast.KindLabeledStatement:
		s := node.AsLabeledStatement()
		switch s.Statement.Kind {
		case ast.KindForStatement, ast.KindWhileStatement, ast.KindDoStatement, ast.KindForOfStatement:
			l.core.pending = l.name(s.Label)
			l.statement(s.Statement)
		default:
			if hasLooseJump(s.Statement) {
				l.unsupported(node, "labeled_statement")
				return true
			}
			l.core.pending = l.name(s.Label)
			l.line(node, "while "+l.loopLabel()+"true {")
			l.loopBody(s.Statement, loopStep{})
			l.line(node, "break")
			l.line(node, "}")
		}
		return true
	}
	return false
}

func (l *lowerer) loopLabel() string {
	name := l.core.pending
	if name == "" {
		return ""
	}
	l.core.pending = ""
	if l.core.labels == nil {
		l.core.labels = make(map[string]int)
	}
	l.core.labels[name] = len(l.steps)
	return name + " := "
}

func (l *lowerer) labeledControl(node *ast.Node) {
	name := l.name(node.Label())
	index, ok := l.core.labels[name]
	if !ok {
		l.fail(node, "lower.label", "unknown loop label "+name)
		return
	}
	if node.Kind == ast.KindBreakStatement {
		l.line(node, "break "+name)
		return
	}
	l.emitLoopStep(l.steps[index], node)
	l.line(node, "continue "+name)
}

func (l *lowerer) uninitializedBinding(decl *ast.Node, global bool) {
	name := l.declaredName(decl.Name())
	if !global {
		name = l.binding(decl.Name())
	}
	var typ string
	if decl.Type() != nil {
		typ = l.typeNode(decl.Type())
	} else {
		typ = l.resolvedType(decl, l.check.GetTypeAtLocation(decl.Name()))
	}
	end := ""
	if global {
		end = ";"
	}
	l.line(decl, name+": "+typ+end)
}

func (l *lowerer) startGeneric(node *ast.Node, hasModification bool) {
	l.genericTypes = make(map[*ast.Symbol]bool)
	for _, parameter := range node.TypeParameters() {
		typ := parameter.AsTypeParameterDeclaration()
		if typ.DefaultType != nil || typ.Constraint != nil && (hasModification || !l.nativeText) {
			l.fail(parameter, "contract.modify_parameter", "use the modify predicate to constrain this generic parameter")
			return
		}
		if typ.Constraint != nil && !l.nativeGenericConstraint(typ.Constraint, l.check.GetSymbolAtLocation(parameter.Name())) {
			l.fail(typ.Constraint, "native.generic_constraint", "native generic constraints require native scalar types, a procedure signature, named required record fields or capture safety")
			return
		}
		l.genericTypes[l.check.GetSymbolAtLocation(parameter.Name())] = false
	}
}

func (l *lowerer) nativeGenericConstraint(node *ast.Node, binder *ast.Symbol) bool {
	switch node.Kind {
	case ast.KindParenthesizedType:
		return l.nativeGenericConstraint(node.Type(), binder)
	case ast.KindUnionType:
		parts := node.AsUnionTypeNode().Types.Nodes
		if len(parts) == 0 {
			return false
		}
		for _, part := range parts {
			if !l.nativeScalarConstraint(part) {
				return false
			}
		}
		return true
	case ast.KindTypeReference:
		ref := node.AsTypeReferenceNode()
		if ref.TypeName.Kind == ast.KindIdentifier && ref.TypeName.Text() == "NativeCaptureSafe" && l.isNative(ref.TypeName) && len(node.TypeArguments()) == 1 {
			arg := node.TypeArguments()[0]
			return arg.Kind == ast.KindTypeReference && len(arg.TypeArguments()) == 0 && l.check.GetSymbolAtLocation(arg.AsTypeReferenceNode().TypeName) == binder
		}
		return l.nativeScalarConstraint(node)
	case ast.KindStringKeyword, ast.KindBooleanKeyword, ast.KindBigIntKeyword, ast.KindNumberKeyword:
		return l.nativeScalarConstraint(node)
	case ast.KindIntersectionType:
		parts := node.AsIntersectionTypeNode().Types.Nodes
		if len(parts) == 0 {
			return false
		}
		for _, part := range parts {
			if !l.nativeGenericConstraint(part, binder) {
				return false
			}
		}
		return true
	case ast.KindFunctionType:
		if len(node.TypeParameters()) != 0 {
			return false
		}
		for _, parameter := range node.Parameters() {
			decl := parameter.AsParameterDeclaration()
			if parameter.Name().Kind != ast.KindIdentifier || decl.DotDotDotToken != nil || decl.QuestionToken != nil || decl.Type == nil || parameter.Name().Text() == "this" {
				return false
			}
			l.typeNode(decl.Type)
		}
		l.typeNode(node.Type())
		return true
	case ast.KindTypeLiteral:
		members := node.AsTypeLiteralNode().Members.Nodes
		if len(members) == 0 {
			return false
		}
		for _, member := range members {
			if member.Kind != ast.KindPropertySignature || member.Name().Kind != ast.KindIdentifier || member.QuestionToken() != nil || member.ModifierFlags() != 0 || member.Type() == nil {
				return false
			}
			l.typeNode(member.Type())
		}
		return true
	}
	return false
}

func (l *lowerer) nativeScalarConstraint(node *ast.Node) bool {
	switch node.Kind {
	case ast.KindParenthesizedType:
		return l.nativeScalarConstraint(node.Type())
	case ast.KindStringKeyword, ast.KindBooleanKeyword, ast.KindBigIntKeyword, ast.KindNumberKeyword:
		return true
	case ast.KindTypeReference:
		reference := node.AsTypeReferenceNode()
		return (reference.TypeArguments == nil || len(reference.TypeArguments.Nodes) == 0) && reference.TypeName.Kind == ast.KindIdentifier &&
			l.isNative(reference.TypeName) && nativeScalar(reference.TypeName.Text())
	}
	return false
}

func (l *lowerer) recordMember(member *ast.Node) bool {
	switch member.Kind {
	case ast.KindPropertySignature:
		return member.Type() != nil
	case ast.KindMethodSignature:
		return member.Name().Kind == ast.KindIdentifier && len(member.TypeParameters()) == 0
	}
	return false
}

func (l *lowerer) memberType(member *ast.Node) string {
	if member.Kind == ast.KindMethodSignature {
		return l.procedureType(member)
	}
	return l.typeNode(member.Type())
}

func (l *lowerer) discardedValue(node *ast.Node) bool {
	switch node.Kind {
	case ast.KindStringLiteral, ast.KindNoSubstitutionTemplateLiteral, ast.KindNumericLiteral, ast.KindTrueKeyword, ast.KindFalseKeyword:
		return true
	}
	return false
}

func hasLooseJump(node *ast.Node) bool {
	loose := false
	var visit func(n *ast.Node, inLoop, inSwitch bool)
	visit = func(n *ast.Node, inLoop, inSwitch bool) {
		switch n.Kind {
		case ast.KindBreakStatement:
			if n.Label() == nil && !inLoop && !inSwitch {
				loose = true
			}
		case ast.KindContinueStatement:
			if n.Label() == nil && !inLoop {
				loose = true
			}
		case ast.KindFunctionDeclaration, ast.KindFunctionExpression, ast.KindArrowFunction:
			return
		}
		loop := inLoop || n.Kind == ast.KindForStatement || n.Kind == ast.KindWhileStatement || n.Kind == ast.KindDoStatement || n.Kind == ast.KindForOfStatement || n.Kind == ast.KindForInStatement
		sw := inSwitch || n.Kind == ast.KindSwitchStatement
		n.ForEachChild(func(child *ast.Node) bool {
			visit(child, loop, sw)
			return false
		})
	}
	visit(node, false, false)
	return loose
}

func (l *lowerer) varScope(list *ast.Node) bool {
	if list.Flags&(ast.NodeFlagsLet|ast.NodeFlagsConst) != 0 {
		return true
	}
	statement := list.Parent
	if statement.Kind != ast.KindVariableStatement {
		l.fail(list, "lower.var_scope", "var declarations in loop headers need function-scoped storage")
		return false
	}
	owner := statement.Parent
	if owner.Kind != ast.KindSourceFile && !(owner.Kind == ast.KindBlock && ast.IsFunctionLike(owner.Parent)) {
		l.fail(list, "lower.var_scope", "var declarations in nested blocks need function-scoped storage")
		return false
	}
	for _, decl := range list.AsVariableDeclarationList().Declarations.Nodes {
		symbol := l.check.GetSymbolAtLocation(decl.Name())
		if symbol != nil && len(symbol.Declarations()) != 1 {
			l.fail(decl, "lower.var_scope", "redeclared var bindings need function-scoped storage")
			return false
		}
	}
	return true
}

func (l *lowerer) callableRecord(node *ast.Node) bool {
	decl := node.AsInterfaceDeclaration()
	if decl.Members == nil || len(decl.Members.Nodes) != 1 || decl.Members.Nodes[0].Kind != ast.KindCallSignature {
		return false
	}
	signature := decl.Members.Nodes[0]
	if decl.TypeParameters != nil || len(signature.TypeParameters()) != 0 {
		return false
	}
	l.line(node, l.declaredName(node.Name())+" :: "+l.procedureType(signature)+";")
	return true
}

func literalInitializer(value *ast.Node) bool {
	switch value.Kind {
	case ast.KindParenthesizedExpression:
		return literalInitializer(value.Expression())
	case ast.KindStringLiteral, ast.KindNoSubstitutionTemplateLiteral, ast.KindNumericLiteral, ast.KindBigIntLiteral,
		ast.KindTrueKeyword, ast.KindFalseKeyword:
		return true
	case ast.KindPrefixUnaryExpression:
		return value.AsPrefixUnaryExpression().Operator == ast.KindMinusToken && literalInitializer(value.AsPrefixUnaryExpression().Operand)
	case ast.KindArrayLiteralExpression:
		for _, element := range value.Elements() {
			if !literalInitializer(element) {
				return false
			}
		}
		return true
	case ast.KindObjectLiteralExpression:
		for _, property := range value.AsObjectLiteralExpression().Properties.Nodes {
			if property.Kind != ast.KindPropertyAssignment || !literalInitializer(property.Initializer()) {
				return false
			}
		}
		return true
	}
	return false
}
