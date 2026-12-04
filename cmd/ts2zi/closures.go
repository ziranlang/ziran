package main

import (
	"fmt"
	"strconv"
	"strings"

	"github.com/microsoft/TypeScript/tsc/internal/ast"
	"github.com/microsoft/TypeScript/tsc/internal/checker"
)

type captureField struct {
	symbol *ast.Symbol
	name   string
	cell   bool
}

type closurePlan struct {
	node             *ast.Node
	id               int
	env              string
	entry            string
	emittedEntry     string
	fields           []captureField
	valueUsed        bool
	slots            int
	classConstructor *classPlan
	classMethod      *classPlan
	classFields      *classPlan
}

type closureScope struct {
	plan  *closurePlan
	cells map[*ast.Symbol]*bindingCell
}

type bindingCell struct {
	cell          bool
	root          bool
	rootIndex     int
	variable      string
	initialized   bool
	moduleLexical bool
}

func (l *lowerer) closuresOperation(name string) string {
	l.closureValues = true
	return "__ts_closures." + name
}

func (l *lowerer) closureTemp(prefix string) string {
	l.closureStages++
	return fmt.Sprintf("%s_%d", prefix, l.closureStages)
}

func (l *lowerer) closureCellGet(node *ast.Node, cell string, binding *bindingCell) string {
	args := "(__ts_execution, " + cell + ", " + l.site(node) + ", " + l.closureCompletionPtr() + ")"
	if binding == nil || !binding.moduleLexical {
		return l.closuresOperation("CellGet") + args
	}
	if !l.core.plan.tdzSeen[node] {
		l.core.plan.tdzSeen[node] = true
		l.core.plan.tdzNodes = append(l.core.plan.tdzNodes, node)
	}
	return "__ts_classes.GetModuleCell(__ts_execution, " + cell + ", " + classIntrinsics + ", " + l.site(node) + ", " + l.closureCompletionPtr() + ")"
}

func functionTypeOf(l *lowerer, typ *checker.Type) *checker.Signature {
	if typ == nil {
		return nil
	}
	if len(l.check.GetSignaturesOfType(typ, checker.SignatureKindConstruct)) != 0 {
		return nil
	}
	call := l.check.GetSignaturesOfType(typ, checker.SignatureKindCall)
	if len(call) == 0 {
		return nil
	}
	for range l.check.GetPropertiesOfType(typ) {
		return nil
	}
	return call[0]
}

func (l *lowerer) functionValueType(typ *checker.Type) bool {
	if !l.closureValues {
		return false
	}
	return functionTypeOf(l, typ) != nil
}

func closureFunctionNode(node *ast.Node) bool {
	switch node.Kind {
	case ast.KindFunctionDeclaration, ast.KindArrowFunction, ast.KindFunctionExpression, ast.KindConstructor:
		return true
	case ast.KindMethodDeclaration:
		return node.Parent != nil && (node.Parent.Kind == ast.KindClassDeclaration || node.Parent.Kind == ast.KindClassExpression)
	}
	return false
}

func (l *lowerer) analyzeClosures(file *ast.SourceFile) {
	l.closurePlans = make(map[*ast.Node]*closurePlan)
	l.closureScopes = make(map[*ast.Node]*closureScope)
	l.symbolClosures = make(map[*ast.Symbol]*closureScope)
	l.capturedSymbols = make(map[*ast.Symbol]*bindingCell)
	l.capturedCells = make(map[*ast.Symbol]int)
	l.closureIdentityPlans = make(map[*ast.Symbol]*closurePlan)
	l.functionDeclarations = make(map[*ast.Symbol]*ast.Node)
	l.assignedSymbols = make(map[*ast.Symbol]bool)
	root := &closureScope{}
	l.closureScopes[file.AsNode()] = root
	l.registerClosureBindings(file.AsNode(), root)
	l.walkAssignedSymbols(file.AsNode())
	l.walkClosureReferences(file.AsNode(), root)
	l.hoistIdentityCaptureCells()
}

func (l *lowerer) hoistIdentityCaptureCells() {
	for _, identity := range l.closureIdentityOrder {
		for _, field := range identity.plan.fields {
			if binding := l.capturedSymbols[field.symbol]; binding != nil && !binding.cell {
				binding.cell = true
			}
		}
	}
	for _, plan := range l.closurePlans {
		for index := range plan.fields {
			if binding := l.capturedSymbols[plan.fields[index].symbol]; binding != nil && binding.cell {
				plan.fields[index].cell = true
			}
		}
	}
}

func (l *lowerer) closureScopeOf(node *ast.Node) *closureScope {
	for ancestor := node; ancestor != nil; ancestor = ancestor.Parent {
		if scope := l.closureScopes[ancestor]; scope != nil {
			return scope
		}
	}
	return nil
}

func (l *lowerer) registerClosureBindings(node *ast.Node, scope *closureScope) {
	var inner *closureScope
	switch {
	case closureFunctionNode(node):
		inner = l.newClosureScope(node)
		plan := inner.plan
		plan.valueUsed = node.Kind != ast.KindFunctionDeclaration || node.Parent == nil || node.Parent.Kind != ast.KindSourceFile
		if node.Kind == ast.KindFunctionDeclaration && node.Name() != nil {
			if symbol := l.check.GetSymbolAtLocation(node.Name()); symbol != nil {
				l.symbolClosures[symbol] = scope
				if scope.plan == nil && node.Parent != nil && node.Parent.Kind == ast.KindSourceFile {
					l.functionDeclarations[symbol] = node
				}
			}
		}
		for _, parameter := range node.Parameters() {
			if symbol := l.check.GetSymbolOfDeclaration(parameter); symbol != nil {
				l.symbolClosures[symbol] = inner
			}
		}
	case node.Kind == ast.KindPropertyDeclaration && node.Parent != nil &&
		(node.Parent.Kind == ast.KindClassDeclaration || node.Parent.Kind == ast.KindClassExpression):
		for _, member := range node.Parent.Members() {
			if member.Kind == ast.KindPropertyDeclaration {
				inner = l.closureScopes[member]
				break
			}
		}
		if inner == nil {
			inner = l.newClosureScope(node)
		}
		l.closureScopes[node] = inner
	case node.Kind == ast.KindVariableDeclaration:
		if symbol := l.check.GetSymbolAtLocation(node.Name()); symbol != nil {
			l.symbolClosures[symbol] = scope
		}
	}
	if inner == nil {
		inner = scope
	}
	node.ForEachChild(func(child *ast.Node) bool {
		l.registerClosureBindings(child, inner)
		return false
	})
}

func (l *lowerer) newClosureScope(node *ast.Node) *closureScope {
	id := l.closurePlansCount
	plan := &closurePlan{node: node, id: id, env: fmt.Sprintf("__ts_env_%d", id), entry: fmt.Sprintf("__ts_entry_%d", id)}
	l.closurePlansCount++
	l.closurePlans[node] = plan
	scope := &closureScope{plan: plan, cells: make(map[*ast.Symbol]*bindingCell)}
	l.closureScopes[node] = scope
	return scope
}

func (l *lowerer) walkAssignedSymbols(node *ast.Node) {
	if node.Kind == ast.KindIdentifier {
		parent := node.Parent
		if parent != nil {
			write := false
			switch parent.Kind {
			case ast.KindBinaryExpression:
				b := parent.AsBinaryExpression()
				switch b.OperatorToken.Kind {
				case ast.KindEqualsToken, ast.KindPlusEqualsToken, ast.KindMinusEqualsToken,
					ast.KindAsteriskEqualsToken, ast.KindSlashEqualsToken, ast.KindPercentEqualsToken,
					ast.KindAsteriskAsteriskEqualsToken, ast.KindLessThanLessThanEqualsToken,
					ast.KindGreaterThanGreaterThanEqualsToken, ast.KindGreaterThanGreaterThanGreaterThanEqualsToken,
					ast.KindAmpersandEqualsToken, ast.KindBarEqualsToken, ast.KindCaretEqualsToken:
					write = b.Left == node
				}
			case ast.KindPrefixUnaryExpression, ast.KindPostfixUnaryExpression:
				var operand *ast.Node
				if parent.Kind == ast.KindPrefixUnaryExpression {
					operand = parent.AsPrefixUnaryExpression().Operand
				} else {
					operand = parent.AsPostfixUnaryExpression().Operand
				}
				if operand == node {
					operator := ast.KindUnknown
					if parent.Kind == ast.KindPrefixUnaryExpression {
						operator = parent.AsPrefixUnaryExpression().Operator
					} else {
						operator = parent.AsPostfixUnaryExpression().Operator
					}
					write = operator == ast.KindPlusPlusToken || operator == ast.KindMinusMinusToken
				}
			}
			if write {
				if symbol := l.check.GetSymbolAtLocation(node); symbol != nil {
					l.assignedSymbols[symbol] = true
				}
			}
		}
	}
	node.ForEachChild(func(child *ast.Node) bool {
		l.walkAssignedSymbols(child)
		return false
	})
}

func (l *lowerer) walkClosureReferences(node *ast.Node, scope *closureScope) {
	if l.err != nil {
		return
	}
	inner := scope
	if found := l.closureScopes[node]; found != nil {
		inner = found
	}
	if node.Kind == ast.KindIdentifier {
		if symbol := l.check.GetSymbolAtLocation(node); symbol != nil {
			l.noteClosureReference(node, symbol, scope)
		}
		return
	}
	node.ForEachChild(func(child *ast.Node) bool {
		l.walkClosureReferences(child, inner)
		return false
	})
}

func identifierIsDirectCallee(node *ast.Node) bool {
	parent := node.Parent
	return parent != nil && parent.Kind == ast.KindCallExpression && parent.AsCallExpression().Expression == node
}

func (l *lowerer) noteClosureReference(node *ast.Node, symbol *ast.Symbol, scope *closureScope) {
	if declaredNode := l.functionDeclarations[symbol]; declaredNode != nil {
		if node.Parent == declaredNode {
			return
		}
		if plan := l.closurePlans[declaredNode]; plan != nil && !identifierIsDirectCallee(node) {
			if l.closureEntryModule() && declaredNode.Kind == ast.KindFunctionDeclaration && declaredNode.Name() != nil && l.declaredName(declaredNode.Name()) == l.entryName {
				l.fail(node, "closure.entry_value", "the entry procedure cannot be used as a closure value")
				return
			}
			plan.valueUsed = true
			if l.closureIdentityPlans[symbol] == nil {
				l.closureFunctionGlobal(symbol, declaredNode)
			}
		}
	}
	owner := l.symbolClosures[symbol]
	if owner == nil {
		return
	}
	isFunctionDeclaration := false
	for _, declaration := range symbol.Declarations() {
		if declaration.Kind == ast.KindFunctionDeclaration {
			isFunctionDeclaration = true
		}
	}
	if isFunctionDeclaration && l.functionDeclarations[symbol] == nil {
		nameNode := node.Parent != nil && node.Parent.Kind == ast.KindFunctionDeclaration && node.Parent.Name() == node
		declared := (*ast.Node)(nil)
		for _, declaration := range symbol.Declarations() {
			if declaration.Kind == ast.KindFunctionDeclaration {
				declared = declaration
			}
		}
		if !nameNode && declared != nil && (owner != scope || node.Pos() < declared.Pos()) {
			l.fail(node, "closure.hoisted_capture", "nested function declarations only allow same-scope uses after the declaration")
			return
		}
	}
	if owner == scope {
		return
	}
	if isFunctionDeclaration {
		return
	}
	mutable := false
	loopLet := false
	isParameter := false
	for _, declaration := range symbol.Declarations() {
		switch declaration.Kind {
		case ast.KindVariableDeclaration:
			list := declaration.Parent
			if list != nil && list.Kind == ast.KindVariableDeclarationList {
				if list.Flags&ast.NodeFlagsConst == 0 {
					mutable = true
					if list.Parent != nil && list.Parent.Kind == ast.KindForStatement && list.Flags&ast.NodeFlagsLet != 0 {
						loopLet = true
					}
				}
			}
		case ast.KindParameter:
			isParameter = true
		}
	}
	if isParameter && l.assignedSymbols[symbol] {
		mutable = true
	}
	createdInsideInitializer := false
	for _, declaration := range symbol.Declarations() {
		if declaration.Kind != ast.KindVariableDeclaration {
			continue
		}
		if node.Pos() >= declaration.Pos() && node.End() <= declaration.End() {
			createdInsideInitializer = true
		}
	}
	cell := mutable || loopLet || createdInsideInitializer
	if !cell && node.Pos() < declarationEnd(symbol) {
		cell = true
	}
	if existing := l.capturedSymbols[symbol]; existing != nil {
		cell = cell || existing.cell
	}
	binding := &bindingCell{cell: cell}
	if previous := l.capturedSymbols[symbol]; previous != nil {
		binding = previous
		binding.cell = cell
	} else if owner.plan == nil {
		binding.root = true
		binding.rootIndex = l.closureRootCount
		l.closureRootCount++
		binding.variable = fmt.Sprintf("__ts_roots.c%d", binding.rootIndex)
	} else {
		l.capturedCells[symbol] = len(l.capturedCells) + 1
		binding.variable = fmt.Sprintf("__ts_cell_%d", l.capturedCells[symbol])
	}
	binding.initialized = isParameter
	for _, declaration := range symbol.Declarations() {
		if declaration.Kind == ast.KindVariableDeclaration {
			list := declaration.Parent
			if list != nil && list.Kind == ast.KindVariableDeclarationList && list.Flags&(ast.NodeFlagsLet|ast.NodeFlagsConst) == 0 {
				binding.initialized = true
			}
		}
	}
	l.capturedSymbols[symbol] = binding
	for current := scope; current != nil && current != owner; current = l.parentScope(current) {
		if current.plan == nil {
			break
		}
		l.addCaptureField(current.plan, symbol)
	}
}

func declarationEnd(symbol *ast.Symbol) int {
	end := -1
	for _, declaration := range symbol.Declarations() {
		if declaration.End() > end {
			end = declaration.End()
		}
	}
	return end
}

func (l *lowerer) parentScope(scope *closureScope) *closureScope {
	if scope == nil || scope.plan == nil {
		return nil
	}
	return l.closureScopeOf(scope.plan.node.Parent)
}

func (l *lowerer) addCaptureField(plan *closurePlan, symbol *ast.Symbol) {
	for index := range plan.fields {
		if plan.fields[index].symbol == symbol {
			if binding := l.capturedSymbols[symbol]; binding != nil && binding.cell {
				plan.fields[index].cell = true
			}
			return
		}
	}
	cell := false
	if binding := l.capturedSymbols[symbol]; binding != nil {
		cell = binding.cell
	}
	plan.fields = append(plan.fields, captureField{symbol: symbol, name: fmt.Sprintf("f%d", len(plan.fields)), cell: cell})
}

func (l *lowerer) closurePlanFor(node *ast.Node) *closurePlan {
	if !l.closureValues {
		return nil
	}
	return l.closurePlans[node]
}

func (l *lowerer) capturedBinding(symbol *ast.Symbol) *bindingCell {
	if !l.closureValues || symbol == nil {
		return nil
	}
	return l.capturedSymbols[symbol]
}

func (l *lowerer) currentScope() *closureScope {
	if len(l.closureStack) == 0 {
		return nil
	}
	return l.closureStack[len(l.closureStack)-1]
}

func (l *lowerer) closureCompletionValue() string {
	if l.closureEntry != nil {
		return "output"
	}
	return "__ts_completion"
}

func (l *lowerer) closureCompletionPtr() string {
	if l.closureEntry != nil {
		return "output"
	}
	return "*__ts_completion"
}

func init() {
	externalCallDispatch = func(l *lowerer, call *ast.Node) bool {
		decl := authoredProcedure(l.check, call)
		return l.closureValues && decl != nil && (l.closurePlans[decl] != nil || l.sharedClosureProcedure(call) != nil)
	}
}

func (l *lowerer) closureGuardText(node *ast.Node) string {
	value := l.closureCompletionValue()
	pending := l.closurePending
	l.closurePending = nil
	text := l.completionGuard(node, value)
	l.closurePending = pending
	if text != "" {
		return text
	}
	if l.closureEntry != nil {
		if asyncFunction(l.closureEntry.node) && l.async == nil {
			// The async starter evaluates parameters before entering its step body.
			// An abrupt parameter initializer rejects the already rooted promise.
			return "if " + value + ".kind == .Throw { " +
				l.asyncImport() + ".Reject(__ts_execution, __ts_activation.header.promise, " + value + ".value, " + value + ".site); " +
				value + ".value = " + l.asyncImport() + ".PromiseValue(__ts_activation.header.promise); " + value + ".kind = .Normal; return }"
		}
		return "if " + value + ".kind == .Throw { return }"
	}
	return "if " + value + ".kind == .Throw { " + l.closuresOperation("AbortUncaught") + "(__ts_execution, " + l.closureCompletionPtr() + ") }"
}

func (l *lowerer) closureGuard(node *ast.Node) {
	l.line(node, l.closureGuardText(node))
}

func (l *lowerer) closureCellRead(node *ast.Node, cell string, binding *bindingCell) string {
	stage := l.closureTemp("__ts_stage")
	l.closurePending = append(l.closurePending,
		emittedLine{l.span(node), stage + " := " + l.closureCellGet(node, cell, binding)},
		emittedLine{l.span(node), l.closureGuardText(node)},
	)
	return stage
}

func (l *lowerer) closureRead(node *ast.Node, symbol *ast.Symbol, binding *bindingCell) string {
	for index := len(l.closureStack) - 1; index >= 0; index-- {
		scope := l.closureStack[index]
		if scope.plan == nil {
			break
		}
		for _, field := range scope.plan.fields {
			if field.symbol != symbol {
				continue
			}
			if scope.plan != l.closureEntry {
				l.fail(node, "closure.env_scope", "captured binding resolves outside the active entry")
				return ""
			}
			if field.cell {
				return l.closureCellRead(node, "__ts_env."+field.name, l.capturedBinding(symbol))
			}
			return "__ts_env." + field.name
		}
	}
	if binding == nil || !binding.cell {
		return l.reference(node)
	}
	return l.closureCellRead(node, binding.variable, binding)
}

func (l *lowerer) closureCellRef(node *ast.Node, symbol *ast.Symbol, binding *bindingCell) string {
	for index := len(l.closureStack) - 1; index >= 0; index-- {
		scope := l.closureStack[index]
		if scope.plan == nil {
			break
		}
		for _, field := range scope.plan.fields {
			if field.symbol == symbol && field.cell {
				if scope.plan != l.closureEntry {
					l.fail(node, "closure.env_scope", "captured cell resolves outside the active entry")
					return ""
				}
				return "__ts_env." + field.name
			}
		}
	}
	if binding != nil && binding.cell {
		return binding.variable
	}
	return ""
}

func (l *lowerer) closureWrite(node *ast.Node, symbol *ast.Symbol, binding *bindingCell, value string) string {
	cell := l.closureCellRef(node, symbol, binding)
	if cell == "" {
		return ""
	}
	if binding != nil && binding.moduleLexical {
		stage := l.closureTemp("__ts_assignment")
		l.closurePending = append(l.closurePending, emittedLine{l.span(node), stage + " := " + l.closureFrameValue(node, value)})
		l.closurePending = append(l.closurePending,
			emittedLine{l.span(node), "unused " + l.closureCellGet(node, cell, binding)},
			emittedLine{l.span(node), l.closureGuardText(node)},
		)
		value = stage
	}
	return l.closuresOperation("CellSet") + "(" + cell + ", " + value + ")"
}

func (l *lowerer) closureValueType() string {
	return l.scalarOperation("Value")
}

func (l *lowerer) closureProject(node *ast.Node, value string) string {
	switch scalarKinds(l.check.GetTypeAtLocation(node)) {
	case scalarNumber:
		return l.scalarOperation("NumberProjection") + "(" + value + ")"
	case scalarBoolean:
		return "((" + value + ").number != 0.0)"
	case scalarString:
		return l.scalarOperation("StringRef") + "(" + value + ")"
	}
	return value
}

func (l *lowerer) closureBox(node *ast.Node, value string) string {
	switch scalarKinds(l.check.GetTypeAtLocation(node)) {
	case scalarNumber:
		return l.scalarOperation("Number") + "(" + value + ")"
	case scalarBoolean:
		return l.scalarOperation("Boolean") + "(" + value + ")"
	case scalarString:
		return l.scalarOperation("String") + "(" + value + ")"
	}
	return value
}

func (l *lowerer) closureArgumentValue(node *ast.Node) string {
	if l.scalarNeedsTag(node) || l.valueTagged(l.check.GetContextualType(node, 0)) {
		return l.scalarValue(node)
	}
	return l.closureBox(node, l.expression(node))
}

func (l *lowerer) closureSlot() int {
	if l.frame == nil {
		return 0
	}
	slot := l.frame.slots
	l.frame.slots++
	return slot
}

func (l *lowerer) closureFrameValue(node *ast.Node, value string) string {
	if l.frame == nil {
		l.fail(node, "closure.frame", "closure values require an activation frame")
		return value
	}
	slot := l.closureSlot()
	return "__ts_objects.RootValue(__ts_execution, __ts_frame, " + fmt.Sprint(slot) + ", " + value + ")"
}

func (l *lowerer) closureCellAlloc(binding *bindingCell, node *ast.Node, value string, initialized bool) {
	operation := l.closuresOperation("CellNew") + "(__ts_execution, " + value + ", " + fmt.Sprint(initialized) + ")"
	if binding.root {
		l.line(node, binding.variable+" = "+operation)
		return
	}
	l.line(node, binding.variable+" := "+operation)
	l.line(node, l.closuresOperation("RootPointer")+"(__ts_execution, __ts_frame, "+fmt.Sprint(l.closureSlot())+", cast(*void)"+binding.variable+")")
}

// Call frames contain boxed JavaScript values, including for scalar parameters.
// A missing argument is undefined; it must never index past the actual arguments.
func (l *lowerer) closureArgumentValueFromFrame(index int) string {
	return fmt.Sprintf("(ifx frame.argumentCount > %d then frame.arguments[%d] else %s())", index, index, l.scalarOperation("Undefined"))
}

func (l *lowerer) closureParameterValue(parameter *ast.Node, index int) string {
	if parameter.AsParameterDeclaration().DotDotDotToken != nil {
		return l.closureRestParameterValue(parameter, index)
	}
	value := l.closureTemp("__ts_parameter")
	l.line(parameter, value+" := "+l.closureFrameValue(parameter, l.closureArgumentValueFromFrame(index)))
	if initializer := parameter.Initializer(); initializer != nil {
		l.line(parameter, "if "+value+".tag == .Undefined {")
		// Emit the initializer and any staged operations inside the branch, once.
		l.line(initializer, value+" = "+l.closureFrameValue(initializer, l.closureArgumentValue(initializer)))
		l.line(parameter, "}")
	}
	return value
}

func (l *lowerer) closureRestParameterValue(parameter *ast.Node, index int) string {
	storage := l.declaredType(l.check.GetSymbolOfDeclaration(parameter))
	if l.closureArrayElements(storage) == nil {
		return l.fail(parameter, "parameter.rest_type", "rest parameters require a supported managed array type")
	}
	array := l.arrayStage(parameter, l.closureFrameValue(parameter, l.closuresOperation("ArrayNew")+"(__ts_execution, 0)"))
	position := l.closureTemp("__ts_rest_index")
	l.line(parameter, position+": s64 = "+fmt.Sprint(index))
	l.line(parameter, "while "+position+" < frame.argumentCount {")
	l.arrayThrowInvalidLength(parameter, "!"+l.closuresOperation("ArrayAppend")+"(__ts_execution, "+array+", frame.arguments["+position+"])")
	l.line(parameter, position+" += 1")
	l.line(parameter, "}")
	return array
}

func (l *lowerer) emitClosureParameterCells(parameters []*ast.Node) {
	// A default closure can capture a later parameter. Allocate its cell before
	// evaluating any defaults, then initialize parameters from left to right.
	for _, parameter := range parameters {
		binding := l.capturedBinding(l.check.GetSymbolOfDeclaration(parameter))
		if binding != nil && binding.cell {
			l.closureCellAlloc(binding, parameter, l.scalarOperation("Undefined")+"()", false)
		}
	}
}

func (l *lowerer) emitClosureParameter(parameter *ast.Node, index int) {
	symbol := l.check.GetSymbolOfDeclaration(parameter)
	name := l.binding(parameter.Name())
	storage := l.declaredType(symbol)
	value := l.closureParameterValue(parameter, index)
	if binding := l.capturedBinding(symbol); binding != nil && binding.cell {
		l.line(parameter, l.closuresOperation("CellInitialize")+"("+binding.variable+", "+value+")")
		return
	}
	if l.arrayNumberBinding(symbol) || l.valueTagged(storage) {
		l.line(parameter, name+": "+l.closureValueType()+" = "+value)
		return
	}
	var typ string
	if parameter.Type() != nil {
		typ = l.typeNode(parameter.Type())
	} else {
		typ = l.resolvedType(parameter, storage)
	}
	l.line(parameter, name+": "+typ+" = "+l.asyncProject(value, symbol))
}

func (l *lowerer) beginClosureEntry(plan *closurePlan, name string, public bool) {
	priorHandler := l.handler
	l.handler = nil
	defer func() { l.handler = priorHandler }()
	if l.asyncEntry(plan, name, public) {
		return
	}
	priorAsync := l.async
	l.async = nil
	defer func() { l.async = priorAsync }()
	plan.emittedEntry = name
	scope := l.closureScopes[plan.node]
	l.closureStack = append(l.closureStack, scope)
	priorBody, priorSteps, priorResult, priorFrame := l.body, l.steps, l.result, l.frame
	priorPending, priorEntry, priorUsed := l.closurePending, l.closureEntry, l.used
	var lines []emittedLine
	l.body = &lines
	l.steps = nil
	l.frame = &managedFrame{bindings: make(map[*ast.Symbol]int)}
	l.closurePending = nil
	l.used = make(map[string]bool)
	priorDefer := l.closureDefer
	l.closureDefer = false
	l.closureEntry = plan
	decl := plan.node
	l.result = nil
	if plan.classFields == nil {
		l.result = l.check.GetReturnTypeOfSignature(l.check.GetSignatureFromDeclaration(decl))
	}
	if plan.classConstructor != nil {
		l.emitClassConstructorStart(plan.classConstructor)
	} else if len(plan.fields) != 0 {
		l.line(decl, "__ts_env := cast(*"+plan.env+")frame.callee.environment")
	}
	if plan.classFields != nil {
		l.emitInstanceFields(plan.classFields)
	} else {
		l.emitClosureParameterCells(decl.Parameters())
		for index, parameter := range decl.Parameters() {
			l.emitClosureParameter(parameter, index)
		}
		body := decl.Body()
		if body != nil && body.Kind == ast.KindBlock {
			l.closureFunctionPrologue(body)
			l.beginEntryHandler(decl, "<<output", "return", l.scalarOperation("Value"), l.closureArgumentValue,
				[]string{"output.value = __ts_result", "output.kind = .Normal"})
			for _, statement := range body.Statements() {
				l.statement(statement)
			}
			l.endHandler(decl)
		} else if body != nil {
			l.closureReturnStatement(body, body)
		}
	}
	l.line(decl, "output.kind = .Normal")
	l.line(decl, "output.value = "+l.scalarOperation("Undefined")+"()")
	if plan.classConstructor != nil {
		l.finishClassConstructor(decl, plan.classConstructor)
	}
	l.closureEntry = priorEntry
	l.closureDefer = priorDefer
	plan.slots = l.frame.slots
	l.body, l.steps, l.result, l.frame = priorBody, priorSteps, priorResult, priorFrame
	l.closurePending, l.used = priorPending, priorUsed
	l.closureStack = l.closureStack[:len(l.closureStack)-1]
	l.emitClosureAlias(plan, name, public, lines)
}

func (l *lowerer) emitClosureAlias(plan *closurePlan, name string, public bool, lines []emittedLine) {
	decl := plan.node
	span := l.span(decl)
	scopeKeyword := "#scope_file"
	if public {
		scopeKeyword = "#scope_export"
	}
	var alias []emittedLine
	alias = append(alias, emittedLine{span, scopeKeyword})
	alias = append(alias, emittedLine{span, name + " :: (context: *" + l.scalarOperation("Context") + ", frame: *__ts_values.CallFrame, output: *__ts_values.Completion) {"})
	alias = append(alias, emittedLine{span, "__ts_execution := context"})
	alias = append(alias, emittedLine{span, "__ts_frame := __ts_objects.OpenProcedureFrame(__ts_execution, " + fmt.Sprint(l.frameSlotsOf(plan, lines)) + ")"})
	alias = append(alias, emittedLine{span, "defer __ts_objects.CloseValueFrame(__ts_execution, __ts_frame)"})
	alias = append(alias, l.spliceClosureBodies(lines)...)
	alias = append(alias, emittedLine{span, "}"})
	l.aliases = append(l.aliases, emittedAlias{alias, public})
}

func (l *lowerer) frameSlotsOf(plan *closurePlan, lines []emittedLine) int {
	if plan.slots == 0 {
		return len(plan.fields) + 4
	}
	return plan.slots
}

func (l *lowerer) closureCurrentValue(node *ast.Node, symbol *ast.Symbol) string {
	for index := len(l.closureStack) - 1; index >= 0; index-- {
		scope := l.closureStack[index]
		if scope.plan == nil {
			break
		}
		for _, field := range scope.plan.fields {
			if field.symbol != symbol {
				continue
			}
			if scope.plan != l.closureEntry {
				l.fail(node, "closure.env_scope", "captured binding resolves outside the active entry")
				return ""
			}
			if field.cell {
				return l.closureCellRead(node, "__ts_env."+field.name, l.capturedBinding(symbol))
			}
			return "__ts_env." + field.name
		}
	}
	binding := l.capturedSymbols[symbol]
	if binding != nil && binding.cell {
		return l.closureCellRead(node, binding.variable, binding)
	}
	for _, declaration := range symbol.Declarations() {
		if declaration.Kind == ast.KindVariableDeclaration || declaration.Kind == ast.KindParameter {
			if l.arrayNumberBinding(symbol) {
				return l.reference(declaration.Name())
			}
			return l.closureBox(declaration.Name(), l.reference(declaration.Name()))
		}
	}
	return l.closureBox(node, l.reference(node))
}

func (l *lowerer) closureEnvironment(plan *closurePlan) string {
	for _, field := range plan.fields {
		if field.cell && l.closureCellRef(plan.node, field.symbol, l.capturedSymbols[field.symbol]) == "" {
			l.fail(plan.node, "closure.capture_cell", "captured binding has no allocated cell")
			return ""
		}
	}
	environment := "null"
	if len(plan.fields) != 0 {
		environment = l.closureTemp("__ts_env_ptr")
		l.closurePending = append(l.closurePending, emittedLine{l.span(plan.node), environment + " := cast(*" + plan.env + ")" + l.closuresOperation("EnvAlloc") + "(__ts_execution, __ts_env_layout_" + fmt.Sprint(plan.id) + ")"})
		l.closurePending = append(l.closurePending, emittedLine{l.span(plan.node), l.closuresOperation("RootPointer") + "(__ts_execution, __ts_frame, " + fmt.Sprint(l.closureSlot()) + ", cast(*void)" + environment + ")"})
	}
	for _, field := range plan.fields {
		value := ""
		if field.cell {
			value = l.closureCellRef(plan.node, field.symbol, l.capturedSymbols[field.symbol])
		} else {
			value = l.closureCurrentValue(plan.node, field.symbol)
		}
		l.closurePending = append(l.closurePending, emittedLine{l.span(plan.node), environment + "." + field.name + " = " + value})
	}
	if len(plan.fields) != 0 {
		return "cast(*void)" + environment
	}
	return environment
}

func (l *lowerer) closureCreation(plan *closurePlan) string {
	environment := l.closureEnvironment(plan)
	if l.err != nil {
		return ""
	}
	closure := l.closureTemp("__ts_closure")
	l.closurePending = append(l.closurePending, emittedLine{l.span(plan.node), closure + " := " + l.closuresOperation("MakeClosure") + "(__ts_execution, " + l.closureEmittedName(plan) + ", " + environment + ")"})
	l.closurePending = append(l.closurePending, emittedLine{l.span(plan.node), "unused " + l.closureFrameValue(plan.node, closure)})
	return closure
}

func (l *lowerer) closureEntryName(plan *closurePlan) string {
	if plan.node.Kind == ast.KindFunctionDeclaration && plan.node.Name() != nil {
		return l.declaredName(plan.node.Name())
	}
	return plan.entry
}

func (l *lowerer) closureEmittedName(plan *closurePlan) string {
	if plan.emittedEntry != "" {
		return plan.emittedEntry
	}
	return l.closureEntryName(plan)
}

type closureDispatch struct {
	entry    string
	callee   string
	receiver string
}

func (l *lowerer) closureDispatchReceiver() string {
	return l.scalarOperation("Undefined") + "()"
}

func (l *lowerer) closureDispatchReference(node *ast.Node) closureDispatch {
	if value := l.asyncPlannedValue(node); value != "" {
		return closureDispatch{callee: value, receiver: l.closureDispatchReceiver()}
	}
	current := node
	for current != nil && current.Kind == ast.KindParenthesizedExpression {
		current = current.Expression()
	}
	if binding := l.namespaceClosureBinding(current); binding != nil {
		callee := l.closureFrameValue(current, l.closureCellRead(current, binding.variable, binding))
		return closureDispatch{callee: callee, receiver: l.closureDispatchReceiver()}
	}
	switch current.Kind {
	case ast.KindArrowFunction, ast.KindFunctionExpression:
		return closureDispatch{callee: l.closureFrameValue(current, l.closureArrow(current)), receiver: l.closureDispatchReceiver()}
	case ast.KindIdentifier:
		symbol := l.check.GetSymbolAtLocation(current)
		if symbol != nil {
			if plan := l.closureIdentityPlans[symbol]; plan != nil {
				if len(plan.fields) == 0 {
					return closureDispatch{entry: l.closureIdentityName(symbol), receiver: l.closureDispatchReceiver()}
				}
				return closureDispatch{callee: l.closureFrameValue(current, l.closureCreation(plan)), receiver: l.closureDispatchReceiver()}
			}
			if l.imports[symbol] != "" && l.capturedBinding(symbol) == nil {
				l.fail(current, "closure.cross_module", "imported procedures cannot be dispatched as closure values")
				return closureDispatch{}
			}
		}
		return closureDispatch{callee: l.closureFrameValue(current, l.closureRead(current, symbol, l.capturedBinding(symbol))), receiver: l.closureDispatchReceiver()}
	case ast.KindPropertyAccessExpression:
		if l.classMember(current) {
			return l.classMemberReference(current)
		}
		if l.closureObjectType(l.check.GetTypeAtLocation(current.Expression())) {
			property := current.AsPropertyAccessExpression()
			receiver := l.closureFrameValue(current, l.closureObjectBase(property.Expression))
			key := l.closuresOperation("MakeString") + "(__ts_execution, " + quoteZiran(property.Name().Text()) + ")"
			callee := l.closureFrameValue(current, l.closuresOperation("GetProperty")+"("+receiver+", "+key+")")
			return closureDispatch{callee: callee, receiver: receiver}
		}
	case ast.KindElementAccessExpression:
		access := current.AsElementAccessExpression()
		base := access.Expression
		for base != nil && base.Kind == ast.KindParenthesizedExpression {
			base = base.Expression()
		}
		baseType := l.check.GetTypeAtLocation(base)
		if l.closureObjectType(baseType) {
			receiver := l.closureFrameValue(current, l.closureObjectBase(base))
			key := l.closureFrameValue(current, l.closureArgumentValue(access.ArgumentExpression))
			callee := l.closureFrameValue(current, l.closuresOperation("GetProperty")+"("+receiver+", "+key+")")
			return closureDispatch{callee: callee, receiver: receiver}
		}
		if l.closureArrayElements(baseType) != nil {
			receiver := l.closureFrameValue(current, l.closureObjectBase(base))
			key := l.arrayKey(access.ArgumentExpression)
			callee := l.closureFrameValue(current, l.closuresOperation("ArrayGet")+"("+receiver+", "+key+")")
			return closureDispatch{callee: callee, receiver: receiver}
		}
	case ast.KindCallExpression:
		return closureDispatch{callee: l.closureFrameValue(current, l.closureCallResult(current)), receiver: l.closureDispatchReceiver()}
	}
	return closureDispatch{callee: l.closureFrameValue(current, l.expression(current)), receiver: l.closureDispatchReceiver()}
}

func (l *lowerer) closureObjectBase(base *ast.Node) string {
	switch base.Kind {
	case ast.KindIdentifier:
		return l.closureRead(base, l.check.GetSymbolAtLocation(base), l.capturedBinding(l.check.GetSymbolAtLocation(base)))
	case ast.KindCallExpression:
		return l.closureCallResult(base)
	case ast.KindElementAccessExpression:
		return l.closureElementRead(base)
	}
	return l.expression(base)
}

func (l *lowerer) closureCall(node *ast.Node, dispatch closureDispatch, keepTag bool) string {
	call := node.AsCallExpression()
	arguments := call.Arguments.Nodes
	staged := make([]string, len(arguments))
	for index, argument := range arguments {
		staged[index] = l.closureFrameValue(argument, l.closureArgumentValue(argument))
	}
	operation := "Invoke"
	target := dispatch.callee
	if dispatch.entry != "" {
		operation = "InvokeTarget"
		target = dispatch.entry
	}
	result := l.closureTemp("__ts_result")
	l.closurePending = append(l.closurePending, emittedLine{l.span(node), result + " := " + l.closuresOperation(operation) + "(__ts_execution, " + target + ", " + dispatch.receiver + ", " + l.closureVector(node, staged) + ", " + l.closureCompletionPtr() + ")"})
	l.closurePending = append(l.closurePending, emittedLine{l.span(node), l.closureGuardText(node)})
	l.closurePending = append(l.closurePending, emittedLine{l.span(node), "unused " + l.closureFrameValue(node, result)})
	if keepTag {
		return result
	}
	return l.closureProject(node, result)
}

func (l *lowerer) closureDirectCall(node *ast.Node, plan *closurePlan, keepTag bool) string {
	if plan != nil && len(plan.fields) != 0 {
		return l.closureCall(node, closureDispatch{callee: l.closureFrameValue(plan.node, l.closureCreation(plan)), receiver: l.closureDispatchReceiver()}, keepTag)
	}
	entry := ""
	if plan != nil {
		entry = l.closureEmittedName(plan)
	}
	return l.closureCall(node, closureDispatch{entry: entry, receiver: l.closureDispatchReceiver()}, keepTag)
}

func (l *lowerer) closureVector(node *ast.Node, values []string) string {
	if len(values) == 0 {
		return "null, 0"
	}
	args := l.closureTemp("__ts_args")
	l.closurePending = append(l.closurePending, emittedLine{l.span(node), args + " := " + l.closuresOperation("AllocValues") + "(__ts_execution, " + fmt.Sprint(len(values)) + ")"})
	for index, value := range values {
		l.closurePending = append(l.closurePending, emittedLine{l.span(node), args + "[" + fmt.Sprint(index) + "] = " + value})
	}
	return args + ", " + fmt.Sprint(len(values))
}

func (l *lowerer) closureInitializeValue(node *ast.Node) string {
	return l.closureArgumentValue(node)
}

func (l *lowerer) closureReturnStatement(node *ast.Node, value *ast.Node) {
	if value != nil {
		l.line(node, "output.value = "+l.closureArgumentValue(value))
	} else {
		l.line(node, "output.value = "+l.scalarOperation("Undefined")+"()")
	}
	l.line(node, "output.kind = .Normal")
	if plan := l.activeClassConstructor(); plan != nil {
		l.finishClassConstructor(node, plan)
	}
	l.line(node, "return")
}

func (l *lowerer) closureArrayLiteral(node *ast.Node) string {
	return l.arrayWithElements(node, node.Elements())
}

func (l *lowerer) arrayWithElements(node *ast.Node, elements []*ast.Node) string {
	if l.numericArrayType(l.check.GetTypeAtLocation(node)) && hasArraySpread(elements) {
		return l.arraySpreadLiteral(node, elements)
	}
	array := l.closureTemp("__ts_array")
	l.closurePending = append(l.closurePending, emittedLine{l.span(node), array + " := " + l.closuresOperation("ArrayNew") + "(__ts_execution, " + fmt.Sprint(len(elements)) + ")"})
	l.closurePending = append(l.closurePending, emittedLine{l.span(node), "unused " + l.closureFrameValue(node, array)})
	for index, element := range elements {
		if element.Kind == ast.KindOmittedExpression {
			continue
		}
		if element.Kind == ast.KindSpreadElement {
			return l.fail(element, "array.spread", "array spread requires an iterator")
		}
		l.closurePending = append(l.closurePending, emittedLine{l.span(element), l.closuresOperation("ArraySet") + "(__ts_execution, " + array + ", " + l.scalarOperation("Number") + "(" + fmt.Sprint(index) + ".0), " + l.closureArgumentValue(element) + ")"})
	}
	return array
}

func (l *lowerer) closureArrayElements(typ *checker.Type) *checker.Type {
	if typ == nil {
		return nil
	}
	if typ.Flags()&checker.TypeFlagsObject == 0 {
		return nil
	}
	if !l.check.IsArrayType(typ) {
		return nil
	}
	element := l.check.GetElementTypeOfArrayType(typ)
	if element == nil {
		return nil
	}
	if !(l.numericArrayType(typ) || l.functionValueType(element) || !l.nativeText && l.managedArrayElement(element)) {
		return nil
	}
	return element
}

func (l *lowerer) managedArrayElement(element *checker.Type) bool {
	if element == nil {
		return false
	}
	if scalarKinds(element) != 0 {
		return true
	}
	return l.valueTagged(element) || l.closureObjectType(element)
}

func (l *lowerer) closureObjectType(typ *checker.Type) bool {
	if !l.closureValues || typ == nil || typ.Flags()&checker.TypeFlagsObject == 0 {
		return false
	}
	if typ.IsClass() || typ.IsTupleType() || l.check.IsArrayType(typ) {
		return false
	}
	if len(l.check.GetSignaturesOfType(typ, checker.SignatureKindCall)) != 0 ||
		len(l.check.GetSignaturesOfType(typ, checker.SignatureKindConstruct)) != 0 {
		return false
	}
	if l.managedValueType(typ) {
		return false
	}
	properties := l.check.GetPropertiesOfType(typ)
	if len(properties) == 0 {
		return false
	}
	closureField := false
	for _, property := range properties {
		for _, declaration := range property.Declarations() {
			if ast.GetSourceFileOfNode(declaration).IsDeclarationFile {
				return false
			}
		}
		member := l.declaredType(property)
		if l.functionValueType(member) || l.valueTagged(member) {
			closureField = true
			continue
		}
		if scalarKinds(member) == 0 {
			return false
		}
	}
	return closureField
}

func (l *lowerer) closureObjectLiteral(node *ast.Node) string {
	object := l.closureTemp("__ts_object")
	l.closurePending = append(l.closurePending, emittedLine{l.span(node), object + " := " + l.closuresOperation("ObjectNew") + "(__ts_execution)"})
	l.closurePending = append(l.closurePending, emittedLine{l.span(node), "unused " + l.closureFrameValue(node, object)})
	for _, property := range node.AsObjectLiteralExpression().Properties.Nodes {
		if property.Kind != ast.KindPropertyAssignment {
			l.fail(property, "closure.object_property", "closure object literals require plain data properties")
			return ""
		}
		assignment := property.AsPropertyAssignment()
		l.closurePending = append(l.closurePending, emittedLine{l.span(property), l.closuresOperation("SetProperty") + "(__ts_execution, " + object + ", " + l.closuresOperation("MakeString") + "(__ts_execution, " + quoteZiran(assignment.Name().Text()) + "), " + l.closureArgumentValue(assignment.Initializer) + ")"})
	}
	return object
}

func (l *lowerer) closurePropertyRead(node *ast.Node) string {
	property := node.AsPropertyAccessExpression()
	base := property.Expression
	for base != nil && base.Kind == ast.KindParenthesizedExpression {
		base = base.Expression()
	}
	receiver := l.closureObjectBase(base)
	stage := l.closureTemp("__ts_prop")
	l.closurePending = append(l.closurePending, emittedLine{l.span(node), stage + " := " + l.closuresOperation("GetProperty") + "(" + receiver + ", " + l.closuresOperation("MakeString") + "(__ts_execution, " + quoteZiran(property.Name().Text()) + ")" + ")"})
	return stage
}

func (l *lowerer) closureArrayWrite(left, right *ast.Node) string {
	receiver, key := l.arrayElementReference(left)
	value := l.closureArgumentValue(right)
	return l.closuresOperation("ArraySet") + "(__ts_execution, " + receiver + ", " + key + ", " + value + ")"
}

func (l *lowerer) closureElementRead(node *ast.Node) string {
	receiver, key := l.arrayElementReference(node)
	return l.arrayStage(node, l.closuresOperation("ArrayGet")+"("+receiver+", "+key+")")
}

func (l *lowerer) closureCallResult(node *ast.Node) string {
	if decl := l.sharedClosureProcedure(node); decl != nil {
		return l.sharedClosureCall(node, decl, false)
	}
	call := node.AsCallExpression()
	if declaredNode := l.closureDeclaredCallee(call.Expression); declaredNode != nil {
		return l.closureDirectCall(node, l.closurePlans[declaredNode], false)
	}
	return l.closureCall(node, l.closureDispatchReference(call.Expression), false)
}

func (l *lowerer) closureDeclaredCallee(callee *ast.Node) *ast.Node {
	for callee != nil && callee.Kind == ast.KindParenthesizedExpression {
		callee = callee.Expression()
	}
	if callee == nil || callee.Kind != ast.KindIdentifier {
		return nil
	}
	symbol := l.check.GetSymbolAtLocation(callee)
	if symbol == nil {
		return nil
	}
	return l.functionDeclarations[symbol]
}

func (l *lowerer) closureFunctionGlobal(symbol *ast.Symbol, node *ast.Node) string {
	plan := l.closurePlans[node]
	if plan == nil {
		return ""
	}
	l.closureIdentityPlans[symbol] = plan
	l.closureIdentityOrder = append(l.closureIdentityOrder, closureIdentityEntry{symbol: symbol, index: len(l.closureIdentityOrder), plan: plan})
	return l.closureIdentityName(symbol)
}

func (l *lowerer) closureIdentityName(symbol *ast.Symbol) string {
	for _, identity := range l.closureIdentityOrder {
		if identity.symbol == symbol {
			return fmt.Sprintf("__ts_roots.v%d", identity.index)
		}
	}
	return ""
}

func (l *lowerer) closureLoopVarCopies(list *ast.Node, node *ast.Node) {
	for _, decl := range list.AsVariableDeclarationList().Declarations.Nodes {
		symbol := l.check.GetSymbolAtLocation(decl.Name())
		binding := l.capturedBinding(symbol)
		if binding == nil || !binding.cell {
			continue
		}
		next := l.closureTemp("__ts_loop_next")
		l.line(decl, next+" := "+l.closuresOperation("CellNew")+"(__ts_execution, "+l.scalarOperation("Undefined")+"(), false)")
		l.line(decl, l.closuresOperation("CopyCell")+"("+next+", "+binding.variable+")")
		l.line(decl, binding.variable+" = "+next)
	}
	_ = node
}

func (l *lowerer) closureBlockPrologue(block *ast.Node) {
	if block == nil || block.Kind != ast.KindBlock {
		return
	}
	for _, statement := range block.Statements() {
		if statement.Kind != ast.KindVariableStatement {
			continue
		}
		list := statement.AsVariableStatement().DeclarationList
		if list.Flags&(ast.NodeFlagsLet|ast.NodeFlagsConst) == 0 {
			continue
		}
		for _, decl := range list.AsVariableDeclarationList().Declarations.Nodes {
			symbol := l.check.GetSymbolAtLocation(decl.Name())
			binding := l.capturedBinding(symbol)
			if binding == nil || !binding.cell {
				continue
			}
			l.closureCellAlloc(binding, decl, l.scalarOperation("Undefined")+"()", false)
		}
	}
}

func (l *lowerer) closureFunctionPrologue(body *ast.Node) {
	var walk func(node *ast.Node)
	walk = func(node *ast.Node) {
		if node.Kind == ast.KindVariableDeclaration {
			list := node.Parent
			if list != nil && list.Kind == ast.KindVariableDeclarationList && list.Flags&(ast.NodeFlagsLet|ast.NodeFlagsConst) == 0 {
				symbol := l.check.GetSymbolAtLocation(node.Name())
				binding := l.capturedBinding(symbol)
				if binding != nil && binding.cell {
					l.closureCellAlloc(binding, node, l.scalarOperation("Undefined")+"()", true)
				}
			}
		}
		node.ForEachChild(func(child *ast.Node) bool {
			if !closureFunctionNode(child) {
				walk(child)
			}
			return false
		})
	}
	walk(body)
	l.closureBlockPrologue(body)
}

type closureIdentityEntry struct {
	symbol *ast.Symbol
	index  int
	plan   *closurePlan
}

func (l *lowerer) finishClosureAnalysis(file *ast.SourceFile) bool {
	for _, plan := range l.closurePlans {
		if len(plan.fields) != 0 {
			plan.valueUsed = true
		}
		if plan.valueUsed || asyncFunction(plan.node) {
			l.closureValues = true
		}
	}
	if !l.closureValues {
		return false
	}
	for _, plan := range l.closurePlans {
		if len(plan.fields) != 0 {
			found := false
			for _, registered := range l.closureEnvPlans {
				if registered == plan {
					found = true
				}
			}
			if !found {
				l.closureEnvPlans = append(l.closureEnvPlans, plan)
			}
		}
	}
	return true
}

func (l *lowerer) prepareClosureModuleBindings() {
	moduleBindings := make(map[*ast.Symbol]bool)
	for _, node := range l.file.Statements.Nodes {
		if node.Kind != ast.KindVariableStatement || node.ModifierFlags()&ast.ModifierFlagsAmbient != 0 {
			continue
		}
		list := node.AsVariableStatement().DeclarationList
		for _, decl := range list.AsVariableDeclarationList().Declarations.Nodes {
			if decl.Name().Kind != ast.KindIdentifier {
				l.fail(decl, "closure.module_destructuring", "module cells require identifier bindings")
				return
			}
			symbol := l.check.GetSymbolAtLocation(decl.Name())
			if moduleBindings[symbol] {
				continue
			}
			typ := l.declaredType(symbol)
			if typ != nil && typ.Flags()&(checker.TypeFlagsAny|checker.TypeFlagsUnknown) != 0 {
				site := decl.Type()
				if site == nil {
					site = decl.Name()
				}
				l.fail(site, "native.dynamic_type", l.check.TypeToString(typ)+" has no native checked representation")
				return
			}
			moduleBindings[symbol] = true
			binding := l.capturedSymbols[symbol]
			if binding == nil {
				index := l.closureRootCount
				l.closureRootCount++
				binding = &bindingCell{root: true, rootIndex: index, variable: fmt.Sprintf("__ts_roots.c%d", index)}
				l.capturedSymbols[symbol] = binding
			}
			binding.cell = true
			binding.initialized = list.Flags&(ast.NodeFlagsLet|ast.NodeFlagsConst) == 0
			binding.moduleLexical = !binding.initialized
			l.moduleLexicalCells = l.moduleLexicalCells || binding.moduleLexical
			if ast.GetCombinedModifierFlags(node)&ast.ModifierFlagsExport != 0 {
				name := "__ts_binding_" + l.declaredName(decl.Name())
				text := name + " :: () -> *" + l.scalarOperation("ValueCell") + " { return " + binding.variable + " }"
				l.aliases = append(l.aliases, emittedAlias{[]emittedLine{{l.span(decl), text}}, true})
			}
		}
	}
	for _, plan := range l.closurePlans {
		fields := plan.fields[:0]
		for _, field := range plan.fields {
			if !moduleBindings[field.symbol] {
				fields = append(fields, field)
			}
		}
		plan.fields = fields
	}
}

func (l *lowerer) emitClosureModulePrelude() {
	l.closureLine("#scope_module")
	for _, node := range l.file.Statements.Nodes {
		if l.exceptions.bridges[node] {
			l.closureLine("__ts_bridge_process :: #import \"std/guest_process\";")
			break
		}
	}
	l.closureLine("#scope_file")
	l.closureLine("EnsureRealm :: () -> *__ts_values.Context { return " + l.closuresOperation("ModuleRealm") + "() }")
	l.closureLine("")
	l.closureLine("__ts_offset :: (field: *void, base: *void) -> s64 {")
	l.closureLine("    return cast(s64)(cast(usize)field - cast(usize)base)")
	l.closureLine("}")
}

func (l *lowerer) emitPlainContextPrelude() {
	l.closureLine("#scope_module")
	l.closureLine("__ts_session: __ts_closures.RealmSession;")
	l.closureLine("__ts_realm_ready: bool = false;")
	l.closureLine("")
	l.closureLine("#scope_file")
	l.closureLine("EnsureRealm :: () -> *__ts_values.Context {")
	l.closureLine("    if __ts_realm_ready { return *__ts_session.context }")
	l.closureLine("    if !__ts_closures.BeginRealm(*__ts_session) {")
	l.closureLine("        print(\"execution init failed\\n\")")
	l.closureLine("        return *__ts_session.context")
	l.closureLine("    }")
	l.closureLine("    __ts_realm_ready = true")
	l.closureLine("    return *__ts_session.context")
	l.closureLine("}")
}

func fileNeedsPlainContext(file *ast.SourceFile) bool {
	found := false
	var scan func(*ast.Node) bool
	scan = func(node *ast.Node) bool {
		if found {
			return true
		}
		if node.Kind == ast.KindCallExpression {
			callee := node.AsCallExpression().Expression
			if callee != nil && callee.Kind == ast.KindIdentifier {
				switch callee.Text() {
				case "BuilderFinish", "TextView":
					found = true
					return true
				}
			}
		}
		return node.ForEachChild(scan)
	}
	scan(file.AsNode())
	return found
}

func (l *lowerer) emitClosureDeclarations() {
	span := l.span(l.file.AsNode())
	for _, plan := range l.closureEnvPlans {
		if len(plan.fields) == 0 {
			continue
		}
		var lines []emittedLine
		lines = append(lines, emittedLine{span, "#scope_file"})
		lines = append(lines, emittedLine{span, plan.env + " :: struct {"})
		for _, field := range plan.fields {
			if field.cell {
				lines = append(lines, emittedLine{span, "    " + field.name + ": *__ts_values.ValueCell;"})
			} else {
				lines = append(lines, emittedLine{span, "    " + field.name + ": __ts_values.Value;"})
			}
		}
		lines = append(lines, emittedLine{span, "}"})
		lines = append(lines, emittedLine{span, "__ts_env_layout_" + fmt.Sprint(plan.id) + ": s32;"})
		l.writeAliasBlock(lines)
	}
	if l.closureRootCount > 0 || len(l.closureIdentityOrder) > 0 {
		var lines []emittedLine
		lines = append(lines, emittedLine{span, "#scope_file"})
		lines = append(lines, emittedLine{span, "__ts_root_storage :: struct {"})
		for index := 0; index < l.closureRootCount; index++ {
			lines = append(lines, emittedLine{span, fmt.Sprintf("    c%d: *__ts_values.ValueCell;", index)})
		}
		for index := range l.closureIdentityOrder {
			lines = append(lines, emittedLine{span, fmt.Sprintf("    v%d: __ts_values.Value;", index)})
		}
		lines = append(lines, emittedLine{span, "}"})
		lines = append(lines, emittedLine{span, "__ts_roots: __ts_root_storage;"})
		lines = append(lines, emittedLine{span, "__ts_roots_layout: s32;"})
		l.writeAliasBlock(lines)
	}
}

func (l *lowerer) emitClosureModuleInit() {
	span := l.span(l.file.AsNode())
	var lines []emittedLine
	lines = append(lines, emittedLine{span, "__ts_prepare_module :: () -> bool {"})
	lines = append(lines, emittedLine{span, "    __ts_execution := EnsureRealm()"})
	lines = append(lines, emittedLine{span, "    if __ts_execution == null { return false }"})
	if l.needsClassRealm() {
		lines = append(lines, emittedLine{span, "    __ts_class_realm = __ts_classes.ModuleClassRealm()"})
		lines = append(lines, emittedLine{span, "    if __ts_class_realm == null { return false }"})
	}
	if l.closureRootCount > 0 || len(l.closureIdentityOrder) > 0 {
		offsetExpressions := make([]string, 0, l.closureRootCount+len(l.closureIdentityOrder))
		for index := 0; index < l.closureRootCount; index++ {
			offsetExpressions = append(offsetExpressions, fmt.Sprintf("__ts_offset(cast(*void)*__ts_probe_roots.c%d, cast(*void)*__ts_probe_roots)", index))
		}
		for index := range l.closureIdentityOrder {
			offsetExpressions = append(offsetExpressions, fmt.Sprintf("__ts_offset(cast(*void)*__ts_probe_roots.v%d.reference, cast(*void)*__ts_probe_roots)", index))
		}
		lines = append(lines, emittedLine{span, "    __ts_probe_roots: __ts_root_storage"})
		lines = append(lines, emittedLine{span, "    __ts_offsets: [" + fmt.Sprint(len(offsetExpressions)) + "]s64 = .[" + strings.Join(offsetExpressions, ", ") + "]"})
		lines = append(lines, emittedLine{span, "    __ts_roots_layout = " + l.closuresOperation("LayoutForPointers") + "(__ts_execution, cast(s64)type_info(__ts_root_storage).size, cast(s64)type_info(__ts_root_storage).align, __ts_offsets[:])"})
		lines = append(lines, emittedLine{span, "    if __ts_roots_layout < 0 { return false }"})
		lines = append(lines, emittedLine{span, "    " + l.closuresOperation("RootGlobals") + "(__ts_execution, __ts_roots_layout, cast(*void)*__ts_roots)"})
	}
	for _, plan := range l.closureEnvPlans {
		if len(plan.fields) == 0 {
			continue
		}
		probe := "__ts_probe_" + fmt.Sprint(plan.id)
		offsets := make([]string, 0, len(plan.fields))
		for _, field := range plan.fields {
			if field.cell {
				offsets = append(offsets, "__ts_offset(cast(*void)*"+probe+"."+field.name+", cast(*void)*"+probe+")")
			} else {
				offsets = append(offsets, "__ts_offset(cast(*void)*"+probe+"."+field.name+".reference, cast(*void)*"+probe+")")
			}
		}
		lines = append(lines, emittedLine{span, "    " + probe + ": " + plan.env})
		lines = append(lines, emittedLine{span, "    __ts_field_offsets_" + fmt.Sprint(plan.id) + ": [" + fmt.Sprint(len(offsets)) + "]s64 = .[" + strings.Join(offsets, ", ") + "]"})
		lines = append(lines, emittedLine{span, "    __ts_env_layout_" + fmt.Sprint(plan.id) + " = " + l.closuresOperation("LayoutForPointers") + "(__ts_execution, cast(s64)type_info(" + plan.env + ").size, cast(s64)type_info(" + plan.env + ").align, __ts_field_offsets_" + fmt.Sprint(plan.id) + "[:])"})
		lines = append(lines, emittedLine{span, "    if __ts_env_layout_" + fmt.Sprint(plan.id) + " < 0 { return false }"})
	}
	priorBody, priorFrame := l.body, l.frame
	var bindings []emittedLine
	l.body = &bindings
	l.frame = &managedFrame{bindings: make(map[*ast.Symbol]int)}
	for index := 0; index < l.closureRootCount; index++ {
		binding := l.capturedRootBinding(index)
		l.closureCellAlloc(binding, l.file.AsNode(), l.scalarOperation("Undefined")+"()", binding.initialized)
	}
	for _, identity := range l.closureIdentityOrder {
		closure := l.closuresOperation("MakeClosure") + "(__ts_execution, " + l.closureEmittedName(identity.plan) + ", null)"
		if len(identity.plan.fields) != 0 {
			closure = l.closureCreation(identity.plan)
		}
		l.line(identity.plan.node, fmt.Sprintf("__ts_roots.v%d = ", identity.index)+closure)
	}
	if l.frame.slots != 0 {
		lines = append(lines, emittedLine{span, "    __ts_frame := __ts_objects.OpenProcedureFrame(__ts_execution, " + fmt.Sprint(l.frame.slots) + ")"})
		lines = append(lines, emittedLine{span, "    defer __ts_objects.CloseValueFrame(__ts_execution, __ts_frame)"})
	}
	l.body, l.frame = priorBody, priorFrame
	lines = append(lines, bindings...)
	lines = append(lines, emittedLine{span, "    return true"})
	lines = append(lines, emittedLine{span, "}"})
	if !l.core.ordered {
		lines = append(lines, emittedLine{span, "__ts_module_ready: bool = __ts_prepare_module();"})
	}
	l.writeAliasBlock(lines)
}

func (l *lowerer) closureLine(text string) {
	l.line(l.file.AsNode(), text)
}

func (l *lowerer) writeAliasBlock(lines []emittedLine) {
	if len(lines) == 0 {
		return
	}
	l.aliases = append(l.aliases, emittedAlias{l.spliceClosureBodies(lines), false})
}

func (l *lowerer) spliceClosureBodies(lines []emittedLine) []emittedLine {
	var out []emittedLine
	var walk func([]emittedLine)
	walk = func(lines []emittedLine) {
		for _, line := range lines {
			rest := line.text
			for {
				open := strings.IndexByte(rest, 0)
				if open < 0 {
					out = append(out, emittedLine{line.span, rest})
					break
				}
				out = append(out, emittedLine{line.span, rest[:open]})
				id, tail, _ := strings.Cut(rest[open+1:], "\x00")
				index, err := strconv.Atoi(id)
				if err != nil || index < 0 || index >= len(l.bodies) {
					out = append(out, emittedLine{line.span, rest[open:]})
					break
				}
				walk(l.bodies[index])
				rest = tail
			}
		}
	}
	walk(lines)
	return out
}

func (l *lowerer) emitClosureMainWrapper(node *ast.Node, name string) {
	result := l.check.GetReturnTypeOfSignature(l.check.GetSignatureFromDeclaration(node))
	kinds := scalarKinds(result)
	isVoid := result.Flags()&checker.TypeFlagsVoid != 0
	if len(node.Parameters()) != 0 || (!isVoid && kinds != scalarNumber && kinds != scalarBoolean) {
		l.fail(node, "closure.entry_signature", "closure programs require no main parameters and a void, number or boolean result")
		return
	}
	resultType := ""
	if !isVoid {
		resultType = " -> " + l.resolvedType(node, result)
	}
	l.closureLine("#scope_export")
	l.closureLine(name + " :: ()" + resultType + " {")
	l.guardModuleEntry(node, "EnsureRealm()")
	if drain := l.asyncDrain("__ts_context"); drain != nil {
		l.closureLine("    __ts_context := EnsureRealm()")
		if resultType != "" {
			l.closureLine("    __ts_result := " + name + "_body(__ts_context)")
		} else {
			l.closureLine("    " + name + "_body(__ts_context)")
		}
		for _, line := range drain {
			l.closureLine(line)
		}
		if resultType != "" {
			l.closureLine("    return __ts_result")
		}
	} else if isVoid {
		l.closureLine("    " + name + "_body(EnsureRealm())")
	} else {
		l.closureLine("    return " + name + "_body(EnsureRealm())")
	}
	l.closureLine("}")
	span := l.span(node)
	var alias []emittedLine
	alias = append(alias, emittedLine{span, "#scope_export"})
	alias = append(alias, emittedLine{span, name + "_body :: (context: *" + l.scalarOperation("Context") + ")" + resultType + " {"})
	alias = append(alias, emittedLine{span, "__ts_execution := context"})
	alias = append(alias, emittedLine{span, "__ts_completion: __ts_values.Completion"})
	alias = append(alias, emittedLine{span, "__ts_frame := __ts_objects.OpenProcedureFrame(__ts_execution, " + fmt.Sprint(l.frame.slots) + ")"})
	alias = append(alias, emittedLine{span, "defer __ts_objects.CloseValueFrame(__ts_execution, __ts_frame)"})
	alias = append(alias, l.closureMainBuffer...)
	alias = append(alias, emittedLine{span, "}"})
	l.writeAliasBlock(alias)
}

func (l *lowerer) capturedRootBinding(index int) *bindingCell {
	for _, binding := range l.capturedSymbols {
		if binding.root && binding.rootIndex == index {
			return binding
		}
	}
	return nil
}

func (l *lowerer) closureArrow(node *ast.Node) string {
	plan := l.closurePlans[node]
	if plan == nil {
		return l.unsupported(node, "closure_plan")
	}
	l.beginClosureEntry(plan, plan.entry, false)
	return l.closureCreation(plan)
}

func (l *lowerer) closureValueExpression(node *ast.Node) string {
	current := node
	for current != nil && current.Kind == ast.KindParenthesizedExpression {
		current = current.Expression()
	}
	if current != nil {
		if plan := l.closurePlans[current]; plan != nil {
			return l.closureArrow(current)
		}
	}
	if node.Kind == ast.KindIdentifier {
		symbol := l.check.GetSymbolAtLocation(node)
		if symbol != nil && l.closureIdentityPlans[symbol] != nil {
			return l.closureIdentityName(symbol)
		}
		if symbol != nil && l.imports[symbol] != "" && l.capturedBinding(symbol) == nil {
			return l.fail(node, "closure.cross_module", "imported procedures cannot be used as closure values")
		}
		return l.closureRead(node, symbol, l.capturedBinding(symbol))
	}
	return l.expression(node)
}

func (l *lowerer) closureEntryModule() bool {
	return l.entryModule != "" && l.entryModule == l.file.FileName()
}

func (l *lowerer) routeClosureDeclaration(node *ast.Node, scope string) {
	if moduleWork(node) {
		l.moduleStatement(node)
		return
	}
	switch node.Kind {
	case ast.KindClassDeclaration:
		l.inModuleBody(node, func() { l.classDeclaration(node) })
	case ast.KindVariableStatement:
		if node.ModifierFlags()&ast.ModifierFlagsAmbient != 0 {
			l.unsupported(node, "closure_ambient_binding")
			return
		}
		l.startLocalBindings()
		l.inModuleBody(node, func() { l.statement(node) })
	case ast.KindFunctionDeclaration:
		if plan := l.closurePlans[node]; plan != nil && node.Name() != nil {
			exported := ast.GetCombinedModifierFlags(node)&ast.ModifierFlagsExport != 0
			name := l.declaredName(node.Name())
			if l.closureEntryModule() && name == l.entryName {
				l.lowerClosureMainBody(node)
				return
			}
			l.beginClosureEntry(plan, name, exported)
			if l.exceptions.bridges[node] {
				l.emitClosureBridge(plan, name)
			}
			return
		}
		l.line(node, scope)
		l.declaration(node)
	case ast.KindInterfaceDeclaration, ast.KindTypeAliasDeclaration:
		var lines []emittedLine
		priorBody := l.body
		l.body = &lines
		l.line(node, scope)
		l.declaration(node)
		l.body = priorBody
		l.writeAliasBlock(lines)
	case ast.KindEnumDeclaration:
		l.line(node, scope)
		l.declaration(node)
	case ast.KindEmptyStatement:
		l.line(node, scope)
		l.declaration(node)
	case ast.KindImportDeclaration:
		return
	default:
		l.statement(node)
	}
}

func (l *lowerer) lowerClosureMainBody(node *ast.Node) {
	l.closureMainNode = node
	l.closureMainName = l.declaredName(node.Name())
	priorBody := l.body
	l.body = &l.closureMainBuffer
	l.frame = &managedFrame{bindings: make(map[*ast.Symbol]int)}
	l.startLocalBindings()
	priorResult, priorEntry, priorDefer := l.result, l.closureEntry, l.closureDefer
	l.result = l.check.GetReturnTypeOfSignature(l.check.GetSignatureFromDeclaration(node))
	l.closureEntry = nil
	l.closureDefer = false
	if body := node.Body(); body != nil && body.Kind == ast.KindBlock {
		l.closureFunctionPrologue(body)
		result := ""
		if l.result.Flags()&checker.TypeFlagsVoid == 0 {
			result = l.resolvedType(node, l.result)
		}
		l.beginEntryHandler(node, "__ts_completion", l.closuresOperation("AbortUncaught")+"(__ts_execution, *__ts_completion)", result, nil, nil)
		for _, statement := range body.Statements() {
			l.statement(statement)
		}
		l.endHandler(node)
	}
	l.result, l.closureEntry, l.closureDefer = priorResult, priorEntry, priorDefer
	l.body = priorBody
}

func (l *lowerer) closureVariableDeclaration(list *ast.Node, decl *ast.Node) bool {
	symbol := l.check.GetSymbolAtLocation(decl.Name())
	binding := l.capturedBinding(symbol)
	if binding != nil && binding.cell {
		if initializer := decl.Initializer(); initializer != nil {
			l.line(decl, l.closuresOperation("CellInitialize")+"("+binding.variable+", "+l.closureInitializeValue(initializer)+")")
		} else if list.Flags&(ast.NodeFlagsLet|ast.NodeFlagsConst) != 0 {
			l.line(decl, l.closuresOperation("CellInitialize")+"("+binding.variable+", "+l.scalarOperation("Undefined")+"())")
		}
		return true
	}
	if l.arrayNumberBinding(symbol) {
		value := ""
		if initializer := decl.Initializer(); initializer != nil {
			value = " = " + l.scalarValue(initializer)
		}
		l.line(decl, l.binding(decl.Name())+": "+l.closureValueType()+value)
		return true
	}
	storage := l.declaredType(symbol)
	if (l.classValueType(storage) || l.closureArrayElements(storage) != nil) && decl.Initializer() != nil {
		name := l.binding(decl.Name())
		l.line(decl, name+": "+l.closureValueType()+" = "+l.closureFrameValue(decl, l.expressionWithTag(decl.Initializer(), true)))
		return true
	}
	if l.functionValueType(storage) {
		if decl.Initializer() == nil {
			return false
		}
		name := l.binding(decl.Name())
		l.line(decl, name+": "+l.closureValueType()+" = "+l.closureFrameValue(decl, l.closureValueExpression(decl.Initializer())))
		return true
	}
	if l.closureObjectType(storage) {
		if decl.Initializer() == nil {
			return false
		}
		name := l.binding(decl.Name())
		l.line(decl, name+": "+l.closureValueType()+" = "+l.closureFrameValue(decl, l.closureObjectValue(decl.Initializer())))
		return true
	}
	return false
}

func (l *lowerer) closureObjectValue(node *ast.Node) string {
	if node.Kind == ast.KindObjectLiteralExpression && l.closureObjectType(l.check.GetTypeAtLocation(node)) {
		return l.closureObjectLiteral(node)
	}
	return l.closureArgumentValue(node)
}

func (l *lowerer) closureConditionHasCaptures(node *ast.Node) bool {
	if l.classNeedsStatements(node) || l.arrayNeedsStatements(node) {
		return true
	}
	found := false
	var walk func(*ast.Node)
	walk = func(current *ast.Node) {
		if found || current == nil {
			return
		}
		if current.Kind == ast.KindIdentifier {
			binding := l.capturedBinding(l.check.GetSymbolAtLocation(current))
			if binding != nil && binding.cell {
				found = true
				return
			}
		}
		current.ForEachChild(func(child *ast.Node) bool {
			walk(child)
			return false
		})
	}
	walk(node)
	return found
}

func (l *lowerer) closureDeferredCondition(node *ast.Node) string {
	prior := l.closureDefer
	l.closureDefer = !l.classNeedsStatements(node) && !l.arrayNeedsStatements(node)
	condition := l.condition(node)
	l.closureDefer = prior
	return condition
}

func (l *lowerer) closureWhileStatement(node *ast.Node) {
	l.line(node, "while "+l.loopLabel()+"true {")
	condition := l.closureDeferredCondition(node.Expression())
	l.flushClosurePending()
	l.line(node, "if !("+condition+") { break }")
	l.loopBody(node.Statement(), loopStep{})
	l.line(node, "}")
}

func (l *lowerer) closurePerIterationFor(node *ast.Node) bool {
	initializer := node.AsForStatement().Initializer
	if initializer == nil || initializer.Kind != ast.KindVariableDeclarationList {
		return false
	}
	if initializer.Flags&(ast.NodeFlagsLet|ast.NodeFlagsConst) != ast.NodeFlagsLet {
		return false
	}
	for _, decl := range initializer.AsVariableDeclarationList().Declarations.Nodes {
		binding := l.capturedBinding(l.check.GetSymbolAtLocation(decl.Name()))
		if binding != nil && binding.cell {
			return true
		}
	}
	return false
}

func (l *lowerer) closureForStatement(node *ast.Node) {
	forNode := node.AsForStatement()
	l.line(node, "{")
	if forNode.Initializer != nil && forNode.Initializer.Kind == ast.KindVariableDeclarationList &&
		forNode.Initializer.Flags&ast.NodeFlagsLet == ast.NodeFlagsLet {
		for _, decl := range forNode.Initializer.AsVariableDeclarationList().Declarations.Nodes {
			binding := l.capturedBinding(l.check.GetSymbolAtLocation(decl.Name()))
			if binding == nil || !binding.cell {
				continue
			}
			l.closureCellAlloc(binding, decl, l.scalarOperation("Undefined")+"()", false)
		}
	}
	l.variableList(forNode.Initializer, false)
	if forNode.Condition != nil {
		condition := l.closureDeferredCondition(forNode.Condition)
		l.flushClosurePending()
		l.line(node, "if "+condition+" {")
	} else {
		l.line(node, "if true {")
	}
	l.line(forNode.Statement, "while true {")
	step := loopStep{expression: forNode.Incrementor}
	l.loopBody(forNode.Statement, step)
	l.closureLoopVarCopies(forNode.Initializer, node)
	l.emitLoopStep(loopStep{expression: forNode.Incrementor}, node)
	if forNode.Condition == nil {
		l.line(forNode.Statement, "}")
		l.line(node, "}")
		l.line(node, "}")
		return
	}
	condition := l.closureDeferredCondition(forNode.Condition)
	l.flushClosurePending()
	l.line(node, "if !("+condition+") { break }")
	l.line(forNode.Statement, "}")
	l.line(node, "}")
	l.line(node, "}")
}

func (l *lowerer) closureCompoundUpdate(node *ast.Node, operand *ast.Node, operator string, right *ast.Node) bool {
	if l.classMember(operand) {
		l.fail(operand, "class.field_update", "compound class field updates require place lowering")
		return true
	}
	target := operand
	for target != nil && target.Kind == ast.KindParenthesizedExpression {
		target = target.Expression()
	}
	if target != nil && l.arrayLengthAccess(target) {
		receiver := l.arrayReceiver(target.Expression())
		old := l.arrayStage(target, l.scalarOperation("Number")+"("+l.arrayReadLengthValue(receiver)+")")
		l.line(node, l.arrayResize(target, receiver, l.arrayNumericUpdate(old, operator, right)))
		return true
	}
	if target != nil && target.Kind == ast.KindElementAccessExpression && l.arrayMember(target) {
		receiver, key := l.arrayElementReference(target)
		old := l.arrayStage(target, l.closuresOperation("ArrayGet")+"("+receiver+", "+key+")")
		l.line(node, l.closuresOperation("ArraySet")+"(__ts_execution, "+receiver+", "+key+", "+l.arrayNumericUpdate(old, operator, right)+")")
		return true
	}
	if target == nil || target.Kind != ast.KindIdentifier {
		return false
	}
	symbol := l.check.GetSymbolAtLocation(target)
	binding := l.capturedBinding(symbol)
	cell := l.closureCellRef(target, symbol, binding)
	if cell == "" {
		if !l.arrayNumberBinding(symbol) {
			return false
		}
		name := l.assignmentTarget(target)
		old := l.arrayStage(target, name)
		l.line(node, name+" = "+l.arrayNumericUpdate(old, operator, right))
		return true
	}
	stage := l.closureTemp("__ts_update")
	l.line(target, stage+" := "+l.closureCellGet(target, cell, binding))
	l.guardLine(node)
	l.line(node, l.closuresOperation("CellSet")+"("+cell+", "+l.arrayNumericUpdate(stage, operator, right)+")")
	return true
}

func (l *lowerer) closureConditional(node *ast.Node, keepTag bool) string {
	ternary := node.AsConditionalExpression()
	kind := scalarKinds(l.check.GetTypeAtLocation(node))
	boxed := kind == 0 || l.scalarNeedsTag(node) || keepTag
	temp := l.closureTemp("__ts_branch")
	valueOf := func(arm *ast.Node) string {
		if boxed {
			return l.closureArgumentValue(arm)
		}
		return l.expression(arm)
	}
	var typ, zero string
	switch {
	case boxed:
		typ, zero = l.closureValueType(), l.scalarOperation("Undefined")+"()"
	case kind == scalarNumber:
		typ, zero = l.resolvedType(node, l.check.GetTypeAtLocation(node)), "0.0"
	case kind == scalarBoolean:
		typ, zero = l.resolvedType(node, l.check.GetTypeAtLocation(node)), "false"
	case kind == scalarString:
		typ = l.resolvedType(node, l.check.GetTypeAtLocation(node))
		zero = l.scalarOperation("StringRef") + "(" + l.closuresOperation("MakeString") + "(__ts_execution, \"\"))"
	default:
		typ, zero = l.closureValueType(), l.scalarOperation("Undefined")+"()"
	}
	l.line(node, temp+": "+typ+" = "+zero)
	condition := l.closureDeferredCondition(ternary.Condition)
	l.flushClosurePending()
	l.line(node, "if "+condition+" {")
	trueValue := valueOf(ternary.WhenTrue)
	l.flushClosurePending()
	l.line(ternary.WhenTrue, temp+" = "+trueValue)
	l.line(node, "} else {")
	falseValue := valueOf(ternary.WhenFalse)
	l.flushClosurePending()
	l.line(ternary.WhenFalse, temp+" = "+falseValue)
	l.line(node, "}")
	if boxed && !keepTag {
		return l.closureProject(node, temp)
	}
	return temp
}

func (l *lowerer) closureConditionalNeedsStatements(node *ast.Node) bool {
	if l.classNeedsStatements(node) || l.arrayNeedsStatements(node) {
		return true
	}
	found := false
	var walk func(*ast.Node)
	walk = func(current *ast.Node) {
		if found || current == nil {
			return
		}
		switch current.Kind {
		case ast.KindCallExpression, ast.KindArrowFunction, ast.KindFunctionExpression:
			found = true
			return
		}
		current.ForEachChild(func(child *ast.Node) bool {
			walk(child)
			return false
		})
	}
	walk(node)
	return found
}

func (l *lowerer) guardLine(node *ast.Node) {
	l.line(node, l.closureGuardText(node))
}

func (l *lowerer) closureCalleeIsClosure(node *ast.Node) bool {
	current := node
	for current != nil && current.Kind == ast.KindParenthesizedExpression {
		current = current.Expression()
	}
	if current == nil {
		return false
	}
	switch current.Kind {
	case ast.KindArrowFunction, ast.KindFunctionExpression:
		return true
	case ast.KindIdentifier:
		symbol := l.check.GetSymbolAtLocation(current)
		if symbol != nil {
			if l.closureIdentityPlans[symbol] != nil {
				return true
			}
			if binding := l.capturedBinding(symbol); binding != nil && binding.cell {
				return true
			}
		}
		return false
	case ast.KindPropertyAccessExpression:
		return l.classMember(current) || l.closureObjectType(l.check.GetTypeAtLocation(current.Expression()))
	case ast.KindElementAccessExpression:
		access := current.AsElementAccessExpression()
		base := access.Expression
		for base != nil && base.Kind == ast.KindParenthesizedExpression {
			base = base.Expression()
		}
		baseType := l.check.GetTypeAtLocation(base)
		return l.closureObjectType(baseType) || l.closureArrayElements(baseType) != nil && !l.numericArrayType(baseType)
	case ast.KindCallExpression:
		return l.functionValueType(l.check.GetTypeAtLocation(current))
	}
	return false
}

func (l *lowerer) closureImportedCallee(node *ast.Node) bool {
	current := node
	for current != nil && current.Kind == ast.KindParenthesizedExpression {
		current = current.Expression()
	}
	if l.namespaceClosureBinding(current) != nil {
		return false
	}
	switch current.Kind {
	case ast.KindIdentifier:
		symbol := l.check.GetSymbolAtLocation(current)
		return symbol != nil && l.imports[symbol] != "" && l.capturedBinding(symbol) == nil
	case ast.KindPropertyAccessExpression:
		return l.closureImportedCallee(current.AsPropertyAccessExpression().Expression)
	}
	return false
}
