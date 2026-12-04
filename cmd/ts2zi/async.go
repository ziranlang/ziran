package main

import (
	"fmt"

	"github.com/microsoft/TypeScript/tsc/internal/ast"
	"github.com/microsoft/TypeScript/tsc/internal/checker"
)

type asyncField struct {
	name    string
	typ     string
	pointer string
}

type asyncActivation struct {
	cells       []string
	name        string
	step        string
	layout      string
	fields      []asyncField
	symbols     map[*ast.Symbol]string
	count       int
	states      map[*ast.Node]int
	ranges      map[*ast.Node][2]int
	pending     map[*ast.Node]string
	expressions map[*ast.Node]*asyncExpressionPlan
	values      map[*ast.Node]string
	inner       map[*ast.Node]bool
}

func asyncFunction(node *ast.Node) bool {
	return node != nil && node.ModifierFlags()&ast.ModifierFlagsAsync != 0
}

func containsAwait(node *ast.Node) bool {
	found := false
	var visit func(*ast.Node) bool
	visit = func(child *ast.Node) bool {
		if found || ast.IsFunctionLike(child) {
			return found
		}
		if child.Kind == ast.KindAwaitExpression {
			found = true
			return true
		}
		return child.ForEachChild(visit)
	}
	visit(node)
	return found
}

func awaitOperand(node *ast.Node) *ast.Node {
	node = unwrapParens(node)
	if node.Kind == ast.KindAwaitExpression {
		return node.Expression()
	}
	return nil
}

func (l *lowerer) asyncImport() string {
	l.asyncValues = true
	return "__ts_async"
}

// Promise handles use the same traced value storage as other managed objects.
// Check the standard-library declaration identity; a user-defined thenable
// does not acquire the native Promise representation merely from its shape.
func (l *lowerer) promiseValueType(typ *checker.Type) bool {
	if l.nativeText || !l.closureValues || typ == nil {
		return false
	}
	if typ.Flags()&checker.TypeFlagsUnion != 0 {
		found := false
		for _, member := range typ.Types() {
			if l.promiseValueType(member) {
				found = true
			} else if kind := scalarKinds(member); kind == 0 || kind&^(scalarNull|scalarUndefined) != 0 {
				return false
			}
		}
		return found
	}
	if typ.Flags()&checker.TypeFlagsObject == 0 || typ.Symbol() == nil || typ.Symbol().Name() != "Promise" {
		return false
	}
	for _, declaration := range typ.Symbol().Declarations() {
		if declaration.Kind == ast.KindInterfaceDeclaration && l.program.IsSourceFileDefaultLibrary(ast.GetSourceFileOfNode(declaration).PathKey()) {
			return l.check.GetPromisedTypeOfPromise(typ) != nil
		}
	}
	return false
}

func (l *lowerer) asyncFieldType(node *ast.Node, symbol *ast.Symbol) (string, string) {
	storage := l.declaredType(symbol)
	if binding := l.capturedBinding(symbol); binding != nil && binding.cell {
		list := node.Parent.Parent
		if list != nil && list.Kind == ast.KindVariableDeclarationList && list.Flags&ast.NodeFlagsLet != 0 &&
			list.Parent != nil && list.Parent.Kind == ast.KindForStatement &&
			list.Parent.AsForStatement().Initializer == list && containsAwait(list.Parent) {
			return "*" + l.scalarOperation("ValueCell"), "."
		}
		for ancestor := node.Parent; ancestor != nil && !ast.IsFunctionLike(ancestor); ancestor = ancestor.Parent {
			switch ancestor.Kind {
			case ast.KindWhileStatement, ast.KindForStatement, ast.KindForOfStatement, ast.KindForInStatement, ast.KindDoStatement:
				l.fail(node, "lower.async.captured_local", "a captured binding declared in a loop of an async function requires a fresh cell per iteration")
				return "", ""
			}
		}
		return "*" + l.scalarOperation("ValueCell"), "."
	}
	if l.functionValueType(storage) || l.closureObjectType(storage) {
		return l.closureValueType(), ".reference"
	}
	if l.arrayNumberBinding(symbol) || l.valueTagged(storage) {
		return l.scalarOperation("Value"), ".reference"
	}
	switch scalarKinds(storage) {
	case scalarNumber:
		return "float64", ""
	case scalarBoolean:
		return "bool", ""
	case scalarString:
		return l.stringType(), "."
	}
	l.fail(node, "lower.async.local_type", "an async function local of type "+l.check.TypeToString(storage)+" has no activation field representation")
	return "", ""
}

func (l *lowerer) asyncProject(value string, symbol *ast.Symbol) string {
	typ := l.declaredType(symbol)
	if l.arrayNumberBinding(symbol) || l.valueTagged(typ) {
		return value
	}
	switch scalarKinds(typ) {
	case scalarNumber:
		return l.scalarOperation("NumberProjection") + "(" + value + ")"
	case scalarBoolean:
		return "(" + value + ".number != 0.0)"
	case scalarString:
		return l.scalarOperation("StringRef") + "(" + value + ")"
	}
	return value
}

func (l *lowerer) asyncPlanActivation(plan *closurePlan, name string) *asyncActivation {
	decl := plan.node
	activation := &asyncActivation{
		name:        fmt.Sprintf("__ts_activation_%d", plan.id),
		step:        name + "__ts_step",
		layout:      fmt.Sprintf("__ts_activation_layout_%d", plan.id),
		symbols:     make(map[*ast.Symbol]string),
		states:      make(map[*ast.Node]int),
		ranges:      make(map[*ast.Node][2]int),
		pending:     make(map[*ast.Node]string),
		expressions: make(map[*ast.Node]*asyncExpressionPlan),
		inner:       make(map[*ast.Node]bool),
	}
	add := func(node *ast.Node, symbol *ast.Symbol) {
		if _, ok := activation.symbols[symbol]; ok {
			return
		}
		typ, pointer := l.asyncFieldType(node, symbol)
		field := fmt.Sprintf("v%d_%s", len(activation.fields), l.name(node))
		activation.fields = append(activation.fields, asyncField{field, typ, pointer})
		activation.symbols[symbol] = "__ts_activation." + field
		if binding := l.capturedBinding(symbol); binding != nil && binding.cell {
			binding.variable = "__ts_activation." + field
			binding.activation = true
			activation.cells = append(activation.cells, field)
		}
	}
	for _, parameter := range decl.Parameters() {
		if parameter.Name().Kind != ast.KindIdentifier {
			l.unsupported(parameter, "async_parameter")
			return nil
		}
		add(parameter.Name(), l.check.GetSymbolOfDeclaration(parameter))
	}
	var collect func(*ast.Node) bool
	collect = func(node *ast.Node) bool {
		if l.err != nil {
			return true
		}
		if ast.IsFunctionLike(node) {
			return false
		}
		switch node.Kind {
		case ast.KindTryStatement:
			if final := node.AsTryStatement().FinallyBlock; final != nil && containsAwait(final) {
				field := fmt.Sprintf("pending%d", len(activation.pending))
				activation.fields = append(activation.fields, asyncField{field, l.scalarOperation("PendingCompletion"), ".value.reference"})
				activation.pending[node] = "__ts_activation." + field
			}
		case ast.KindVariableDeclarationList:
			if node.Flags&(ast.NodeFlagsLet|ast.NodeFlagsConst) == 0 {
				l.unsupported(node, "async_var_binding")
				return true
			}
		case ast.KindVariableDeclaration:
			if node.Name().Kind != ast.KindIdentifier {
				l.unsupported(node, "async_binding_pattern")
				return true
			}
			add(node.Name(), l.check.GetSymbolOfDeclaration(node))
		case ast.KindCatchClause:
			if binding := node.AsCatchClause().VariableDeclaration; binding != nil && binding.Name().Kind == ast.KindIdentifier {
				symbol := l.check.GetSymbolOfDeclaration(binding)
				field := fmt.Sprintf("v%d_%s", len(activation.fields), l.name(binding.Name()))
				activation.fields = append(activation.fields, asyncField{field, l.scalarOperation("Value"), ".reference"})
				activation.symbols[symbol] = "__ts_activation." + field
			}
		}
		return node.ForEachChild(collect)
	}
	collect(decl.Body())
	if l.err != nil {
		return nil
	}
	l.asyncNumber(decl.Body(), activation)
	return activation
}

func asyncAwaitExpression(node *ast.Node) *ast.Node {
	expression := unwrapParens(node)
	if operand := awaitOperand(expression); operand != nil {
		return operand
	}
	if expression.Kind == ast.KindBinaryExpression && expression.AsBinaryExpression().OperatorToken.Kind == ast.KindEqualsToken {
		binary := expression.AsBinaryExpression()
		if unwrapParens(binary.Left).Kind == ast.KindIdentifier {
			return awaitOperand(binary.Right)
		}
	}
	return nil
}

func asyncAwaitList(node *ast.Node) *ast.Node {
	declarations := node.AsVariableDeclarationList().Declarations.Nodes
	if len(declarations) == 1 && declarations[0].Initializer() != nil {
		return awaitOperand(declarations[0].Initializer())
	}
	return nil
}

func asyncAwaitStatement(node *ast.Node) *ast.Node {
	if parent := node.Parent; parent != nil {
		if ast.IsFunctionLike(parent) && parent.Body() == node {
			return awaitOperand(node)
		}
		if parent.Kind == ast.KindForStatement {
			statement := parent.AsForStatement()
			if node == statement.Initializer || node == statement.Incrementor {
				if node.Kind == ast.KindVariableDeclarationList {
					return asyncAwaitList(node)
				}
				return asyncAwaitExpression(node)
			}
		}
	}
	switch node.Kind {
	case ast.KindExpressionStatement:
		return asyncAwaitExpression(node.Expression())
	case ast.KindReturnStatement:
		if value := node.Expression(); value != nil {
			return awaitOperand(value)
		}
	case ast.KindVariableStatement:
		return asyncAwaitList(node.AsVariableStatement().DeclarationList)
	}
	return nil
}

func asyncCondition(node *ast.Node) *ast.Node {
	switch node.Kind {
	case ast.KindIfStatement, ast.KindWhileStatement, ast.KindDoStatement:
		return node.Expression()
	case ast.KindForStatement:
		return node.AsForStatement().Condition
	}
	return nil
}

func (l *lowerer) asyncNumber(node *ast.Node, activation *asyncActivation) {
	var visit func(*ast.Node) bool
	visit = func(child *ast.Node) bool {
		if l.err != nil {
			return true
		}
		if ast.IsFunctionLike(child) {
			return false
		}
		if activation.expressions[child] != nil {
			return false
		}
		if _, condition := activation.states[child]; condition {
			return false
		}
		first := activation.count + 1
		if condition := asyncCondition(child); condition != nil {
			if operand := awaitOperand(condition); operand != nil && !containsAwait(operand) {
				activation.count++
				activation.states[condition] = activation.count
			} else if containsAwait(condition) {
				activation.expressions[condition] = l.asyncPlanExpression(condition, activation)
			}
		}
		if operand := asyncAwaitStatement(child); operand != nil && !containsAwait(operand) {
			activation.count++
			activation.states[child] = activation.count
		} else if expression := asyncExpressionRoot(child); expression != nil && containsAwait(expression) {
			activation.expressions[child] = l.asyncPlanExpression(expression, activation)
		} else if child.Kind == ast.KindAwaitExpression {
			l.fail(child, "lower.async.await_position", "await inside this expression requires a saved resume point")
			return true
		} else {
			child.ForEachChild(visit)
		}
		if activation.count >= first {
			activation.ranges[child] = [2]int{first, activation.count}
		}
		return false
	}
	if node.Kind != ast.KindBlock {
		if operand := awaitOperand(node); operand != nil && !containsAwait(operand) {
			activation.count++
			activation.states[node] = activation.count
			activation.ranges[node] = [2]int{activation.count, activation.count}
		} else if containsAwait(node) {
			if plan := l.asyncPlanExpression(node, activation); plan != nil {
				activation.expressions[node] = plan
				activation.ranges[node] = plan.span
			}
		}
		return
	}
	node.ForEachChild(visit)
}

func (l *lowerer) asyncEmitActivationType(decl *ast.Node, activation *asyncActivation) {
	span := l.span(decl)
	lines := []emittedLine{{span, activation.name + " :: struct {"}, {span, "    header: " + l.asyncImport() + ".ActivationHeader;"}}
	for _, field := range activation.fields {
		lines = append(lines, emittedLine{span, "    " + field.name + ": " + field.typ + ";"})
	}
	lines = append(lines, emittedLine{span, "}"}, emittedLine{span, activation.layout + ": s32 = -1;"})
	l.aliases = append(l.aliases, emittedAlias{lines: lines})
}

func (l *lowerer) asyncLayoutLines(decl *ast.Node, activation *asyncActivation) {
	offsets := []string{
		"__ts_offset(cast(*void)*__ts_probe.header.promise, cast(*void)*__ts_probe)",
		"__ts_offset(cast(*void)*__ts_probe.header.environment, cast(*void)*__ts_probe)",
	}
	for _, field := range activation.fields {
		switch field.pointer {
		case "":
		case ".":
			offsets = append(offsets, "__ts_offset(cast(*void)*__ts_probe."+field.name+", cast(*void)*__ts_probe)")
		default:
			offsets = append(offsets, "__ts_offset(cast(*void)*__ts_probe."+field.name+field.pointer+", cast(*void)*__ts_probe)")
		}
	}
	l.line(decl, "if "+activation.layout+" < 0 {")
	l.line(decl, "__ts_probe: "+activation.name)
	l.line(decl, fmt.Sprintf("__ts_offsets: [%d]s64", len(offsets)))
	for index, offset := range offsets {
		l.line(decl, fmt.Sprintf("__ts_offsets[%d] = %s", index, offset))
	}
	l.line(decl, activation.layout+" = __ts_closures.LayoutForPointers(__ts_execution, cast(s64)type_info("+activation.name+").size, cast(s64)type_info("+activation.name+").align, __ts_offsets[:])")
	l.line(decl, "}")
}

func (l *lowerer) asyncEntry(plan *closurePlan, name string, public bool) bool {
	decl := plan.node
	if !asyncFunction(decl) {
		return false
	}
	if decl.Body() == nil {
		l.unsupported(decl, "async_function")
		return true
	}
	activation := l.asyncPlanActivation(plan, name)
	if activation == nil || l.err != nil {
		return true
	}
	priorAsync := l.async
	l.async = nil
	defer func() { l.async = priorAsync }()
	l.asyncEmitActivationType(decl, activation)
	plan.emittedEntry = name
	scope := l.closureScopes[plan.node]
	l.closureStack = append(l.closureStack, scope)
	defer func() { l.closureStack = l.closureStack[:len(l.closureStack)-1] }()
	priorBody, priorSteps, priorResult, priorFrame := l.body, l.steps, l.result, l.frame
	priorPending, priorEntry, priorUsed, priorDefer := l.closurePending, l.closureEntry, l.used, l.closureDefer
	priorBindings := make(map[*ast.Symbol]string, len(activation.symbols))
	for symbol, place := range activation.symbols {
		priorBindings[symbol] = l.bindings[symbol]
		l.bindings[symbol] = place
	}
	defer func() {
		for symbol, place := range priorBindings {
			if place == "" {
				delete(l.bindings, symbol)
			} else {
				l.bindings[symbol] = place
			}
		}
		l.body, l.steps, l.result, l.frame = priorBody, priorSteps, priorResult, priorFrame
		l.closurePending, l.closureEntry, l.used, l.closureDefer = priorPending, priorEntry, priorUsed, priorDefer
	}()
	l.result = l.check.GetReturnTypeOfSignature(l.check.GetSignatureFromDeclaration(decl))
	l.closureEntry = plan
	l.closureDefer = false

	var starter []emittedLine
	l.body = &starter
	l.steps = nil
	l.frame = &managedFrame{bindings: make(map[*ast.Symbol]int)}
	l.closurePending = nil
	l.used = make(map[string]bool)
	l.asyncLayoutLines(decl, activation)
	l.line(decl, "__ts_activation := cast(*"+activation.name+")__ts_closures.AllocRooted(__ts_execution, "+activation.layout+", null, null, null)")
	l.line(decl, "__ts_closures.RootPointer(__ts_execution, __ts_frame, "+fmt.Sprint(l.closureSlot())+", cast(*void)__ts_activation)")
	l.line(decl, "__ts_activation.header.environment = frame.callee.environment")
	l.line(decl, "__ts_activation.header.promise = "+l.asyncImport()+".NewPromise(__ts_execution, cast(*void)__ts_activation, __ts_class_realm.intrinsics.typeErrorPrototype)")
	if len(plan.fields) != 0 {
		l.line(decl, "__ts_env := cast(*"+plan.env+")__ts_activation.header.environment")
	}
	for _, cell := range activation.cells {
		l.line(decl, "__ts_activation."+cell+" = "+l.closuresOperation("CellNew")+"(__ts_execution, "+l.scalarOperation("Undefined")+"(), false)")
	}
	for index, parameter := range decl.Parameters() {
		value := l.closureParameterValue(parameter, index)
		symbol := l.check.GetSymbolOfDeclaration(parameter)
		if binding := l.capturedBinding(symbol); binding != nil && binding.cell {
			l.line(parameter, l.closuresOperation("CellInitialize")+"("+binding.variable+", "+value+")")
		} else {
			l.line(parameter, activation.symbols[symbol]+" = "+l.asyncProject(value, symbol))
		}
	}
	l.line(decl, l.asyncImport()+".Drive(__ts_execution, *__ts_activation.header, "+activation.step+", .{})")
	l.line(decl, "output.value = "+l.asyncImport()+".PromiseValue(__ts_activation.header.promise)")
	l.line(decl, "output.kind = .Normal")
	plan.slots = l.frame.slots + 1
	l.emitClosureAlias(plan, name, public, starter)

	var step []emittedLine
	l.body = &step
	l.frame = &managedFrame{bindings: make(map[*ast.Symbol]int)}
	l.closurePending = nil
	l.used = make(map[string]bool)
	if len(plan.fields) != 0 {
		l.line(decl, "__ts_env := cast(*"+plan.env+")__ts_activation.header.environment")
	}
	l.beginEntryHandler(decl, "<<output", "return", "", nil, nil)
	l.line(decl, "__ts_resuming := __ts_activation.header.state != 0")
	l.async = activation
	if body := decl.Body(); body.Kind == ast.KindBlock {
		for _, statement := range body.Statements() {
			if l.err != nil {
				break
			}
			l.statement(statement)
		}
	} else if activation.states[body] != 0 || activation.expressions[body] != nil {
		l.asyncStatementHook(body)
	} else if containsAwait(body) {
		l.fail(body, "lower.async.await_position", "await inside an expression requires a statement-capable expression plan")
	} else {
		l.closureReturnStatement(body, body)
	}
	l.async = priorAsync
	l.endHandler(decl)
	if l.err != nil {
		return true
	}
	span := l.span(decl)
	alias := []emittedLine{
		{span, activation.step + " :: (context: *" + l.scalarOperation("Context") + ", job: *" + l.asyncImport() + ".Job, output: *" + l.scalarOperation("Completion") + ") {"},
		{span, "__ts_execution := context"},
		{span, "__ts_frame := __ts_objects.OpenProcedureFrame(__ts_execution, " + fmt.Sprint(l.frame.slots+1) + ")"},
		{span, "defer __ts_objects.CloseValueFrame(__ts_execution, __ts_frame)"},
		{span, "__ts_activation := cast(*" + activation.name + ")job.environment"},
	}
	alias = append(alias, step...)
	alias = append(alias, emittedLine{span, "output.kind = .Normal"}, emittedLine{span, "output.value = " + l.scalarOperation("Undefined") + "()"}, emittedLine{span, "}"})
	l.aliases = append(l.aliases, emittedAlias{lines: alias})
	return true
}

func (l *lowerer) asyncInRange(span [2]int) string {
	if span[0] == span[1] {
		return fmt.Sprintf("__ts_activation.header.state == %d", span[0])
	}
	return fmt.Sprintf("(__ts_activation.header.state >= %d && __ts_activation.header.state <= %d)", span[0], span[1])
}

func (l *lowerer) asyncStatementHook(node *ast.Node) bool {
	a := l.async
	if a == nil || a.inner[node] || l.err != nil {
		return false
	}
	a.inner[node] = true
	span, resumable := a.ranges[node]
	if !resumable {
		l.line(node, "if !__ts_resuming {")
		l.statement(node)
		l.line(node, "}")
		return true
	}
	l.line(node, "if !__ts_resuming || "+l.asyncInRange(span)+" {")
	if state := a.states[node]; state != 0 {
		l.asyncAwait(node, state)
	} else if plan := a.expressions[node]; plan != nil {
		l.asyncExpressionStatement(node, plan)
	} else {
		switch node.Kind {
		case ast.KindBlock, ast.KindTryStatement, ast.KindLabeledStatement:
			l.statement(node)
		case ast.KindIfStatement:
			statement := node.AsIfStatement()
			then := "false"
			if thenSpan, ok := a.ranges[statement.ThenStatement]; ok {
				then = l.asyncInRange(thenSpan)
			}
			condition := statement.Expression
			test := fmt.Sprintf("__ts_test_%d", l.span(node).Start)
			l.line(condition, test+": bool")
			l.asyncResumeBlock(condition)
			l.line(condition, test+" = "+l.asyncTest(condition))
			l.line(condition, "}")
			l.line(node, "if (__ts_resuming && "+then+") || (!__ts_resuming && "+test+") {")
			l.blockContents(statement.ThenStatement)
			if statement.ElseStatement != nil {
				l.line(statement.ElseStatement, "} else {")
				l.blockContents(statement.ElseStatement)
			}
			l.line(node, "}")
		case ast.KindWhileStatement:
			l.line(node, "while "+l.loopLabel()+"true {")
			l.asyncLoopTest(node.Expression())
			l.loopBody(node.Statement(), loopStep{})
			l.line(node, "}")
		case ast.KindForStatement:
			l.asyncFor(node)
		case ast.KindDoStatement:
			first := fmt.Sprintf("__ts_do_first_%d", l.span(node).Start)
			l.line(node, first+" := !__ts_resuming")
			l.line(node, "while "+l.loopLabel()+"true {")
			l.line(node, "if !"+first+" {")
			l.asyncLoopTest(node.Expression())
			l.line(node, "}")
			l.line(node, first+" = false")
			l.loopBody(node.Statement(), loopStep{})
			l.line(node, "}")
		default:
			l.fail(node, "lower.async.await_position", "await inside this statement requires a saved resume point")
		}
	}
	l.line(node, "}")
	return true
}

func (l *lowerer) asyncFor(node *ast.Node) {
	statement := node.AsForStatement()
	initializer := statement.Initializer
	iterationCells := l.closurePerIterationFor(node)
	l.line(node, "{")
	if initializer != nil {
		if iterationCells {
			l.line(initializer, "if !__ts_resuming {")
			for _, decl := range initializer.AsVariableDeclarationList().Declarations.Nodes {
				binding := l.capturedBinding(l.check.GetSymbolOfDeclaration(decl))
				if binding != nil && binding.cell {
					l.closureCellAlloc(binding, decl, l.scalarOperation("Undefined")+"()", false)
				}
			}
			l.line(initializer, "}")
		}
		l.asyncResumeBlock(initializer)
		if state := l.async.states[initializer]; state != 0 {
			l.asyncAwait(initializer, state)
		} else if plan := l.async.expressions[initializer]; plan != nil {
			l.asyncExpressionStatement(initializer, plan)
		} else if initializer.Kind == ast.KindVariableDeclarationList {
			l.variableList(initializer, false)
		} else {
			l.expressionStatement(initializer)
		}
		l.line(initializer, "}")
	}
	first := ""
	if statement.Incrementor != nil {
		first = fmt.Sprintf("__ts_for_first_%d", l.span(node).Start)
		l.line(node, first+" := !__ts_resuming")
	}
	l.line(node, "while "+l.loopLabel()+"true {")
	if iterationCells {
		l.line(initializer, "if !__ts_resuming {")
		l.closureLoopVarCopies(initializer, node)
		l.line(initializer, "}")
	}
	if step := statement.Incrementor; step != nil {
		l.line(step, "if !"+first+" {")
		l.asyncResumeBlock(step)
		if state := l.async.states[step]; state != 0 {
			l.asyncAwait(step, state)
		} else if plan := l.async.expressions[step]; plan != nil {
			l.asyncExpressionStatement(step, plan)
		} else {
			l.expressionStatement(step)
		}
		l.line(step, "}")
		l.line(step, "}")
		l.line(step, first+" = false")
	}
	l.asyncLoopTest(statement.Condition)
	l.loopBody(statement.Statement, loopStep{})
	l.line(node, "}")
	l.line(node, "}")
}

func (l *lowerer) asyncLoopTest(condition *ast.Node) {
	if condition == nil {
		return
	}
	l.asyncResumeBlock(condition)
	l.line(condition, "if !("+l.asyncTest(condition)+") { break }")
	l.line(condition, "}")
}

func (l *lowerer) asyncResumeBlock(node *ast.Node) {
	guard := "!__ts_resuming"
	if state := l.async.states[node]; state != 0 {
		guard += " || " + l.asyncInRange([2]int{state, state})
	} else if plan := l.async.expressions[node]; plan != nil {
		guard += " || " + l.asyncInRange(plan.span)
	}
	l.line(node, "if "+guard+" {")
}

func (l *lowerer) asyncTest(condition *ast.Node) string {
	if state, ok := l.async.states[condition]; ok {
		l.asyncSuspend(condition, awaitOperand(condition), state)
		return l.scalarOperation("ScalarTruthy") + "(job.input.value)"
	}
	if plan := l.async.expressions[condition]; plan != nil {
		return l.scalarOperation("ScalarTruthy") + "(" + l.asyncEvaluate(plan) + ")"
	}
	return l.condition(condition)
}

func (l *lowerer) asyncSuspend(node, operand *ast.Node, state int) {
	l.line(node, "if !__ts_resuming {")
	value := l.closureArgumentValue(operand)
	l.line(node, fmt.Sprintf("__ts_activation.header.state = %d", state))
	l.line(node, l.asyncImport()+".Await(__ts_execution, "+value+", "+l.async.step+", *__ts_activation.header)")
	l.line(node, "return")
	l.line(node, "}")
	l.line(node, "__ts_resuming = false")
	l.line(node, "if job.input.kind == .Throw {")
	l.routeThrow(node, "job.input.value", "job.input.site")
	l.line(node, "}")
}

func (l *lowerer) asyncAwait(node *ast.Node, state int) {
	l.asyncSuspend(node, asyncAwaitStatement(node), state)
	l.asyncStoreResult(node, "job.input.value")
}

func (l *lowerer) asyncStoreResult(node *ast.Node, value string) {
	a := l.async
	list := node
	if node.Kind == ast.KindVariableStatement {
		list = node.AsVariableStatement().DeclarationList
	}
	if list.Kind == ast.KindVariableDeclarationList {
		binding := list.AsVariableDeclarationList().Declarations.Nodes[0]
		symbol := l.check.GetSymbolOfDeclaration(binding)
		if captured := l.capturedBinding(symbol); captured != nil && captured.cell {
			l.line(node, l.closuresOperation("CellInitialize")+"("+a.symbols[symbol]+", "+value+")")
		} else {
			l.line(node, a.symbols[symbol]+" = "+l.asyncProject(value, symbol))
		}
		return
	}
	if node.Kind == ast.KindReturnStatement || node.Parent != nil && ast.IsFunctionLike(node.Parent) && node.Parent.Body() == node {
		l.asyncReturn(node, value)
		return
	}
	expression := node
	if node.Kind == ast.KindExpressionStatement {
		expression = node.Expression()
	}
	expression = unwrapParens(expression)
	if expression.Kind == ast.KindBinaryExpression && expression.AsBinaryExpression().OperatorToken.Kind == ast.KindEqualsToken {
		target := unwrapParens(expression.AsBinaryExpression().Left)
		symbol := l.check.GetSymbolAtLocation(target)
		if write := l.closureWrite(target, symbol, l.capturedBinding(symbol), value); write != "" {
			l.line(node, write)
		} else {
			l.line(node, l.reference(target)+" = "+l.asyncProject(value, symbol))
		}
	}
}

func (l *lowerer) asyncReturn(node *ast.Node, value string) {
	if !l.route(node, pendingReturn, value, "") {
		l.line(node, "output.value = "+value)
		l.line(node, "output.kind = .Normal")
		l.line(node, "return")
	}
}

func (l *lowerer) asyncVariables(list *ast.Node) bool {
	a := l.async
	if a == nil {
		return false
	}
	for _, binding := range list.AsVariableDeclarationList().Declarations.Nodes {
		symbol := l.check.GetSymbolOfDeclaration(binding)
		place := a.symbols[symbol]
		if initializer := binding.Initializer(); initializer != nil {
			if containsAwait(initializer) {
				l.fail(initializer, "lower.async.await_position", "await inside an expression requires a statement-capable expression plan")
				return true
			}
			storage := l.declaredType(symbol)
			if captured := l.capturedBinding(symbol); captured != nil && captured.cell {
				l.line(binding, l.closuresOperation("CellInitialize")+"("+place+", "+l.closureInitializeValue(initializer)+")")
			} else if l.arrayNumberBinding(symbol) {
				l.line(binding, place+" = "+l.scalarValue(initializer))
			} else if l.functionValueType(storage) {
				l.line(binding, place+" = "+l.closureValueExpression(initializer))
			} else if l.closureObjectType(storage) {
				l.line(binding, place+" = "+l.closureObjectValue(initializer))
			} else {
				l.line(binding, place+" = "+l.valueFor(initializer, storage))
			}
		} else if captured := l.capturedBinding(symbol); captured != nil && captured.cell && list.Flags&(ast.NodeFlagsLet|ast.NodeFlagsConst) != 0 {
			l.line(binding, l.closuresOperation("CellInitialize")+"("+place+", "+l.scalarOperation("Undefined")+"())")
		}
	}
	return true
}

func (l *lowerer) asyncCatchEntry(clause *ast.Node, condition string) string {
	if l.async == nil {
		return condition
	}
	condition = "(!__ts_resuming && " + condition + ")"
	if span, ok := l.async.ranges[clause]; ok {
		condition += " || (__ts_resuming && " + l.asyncInRange(span) + ")"
	}
	return condition
}

func (l *lowerer) asyncCatchBinding(binding *ast.Node, value string) bool {
	if l.async == nil {
		return false
	}
	l.line(binding, "if !__ts_resuming {")
	l.line(binding, l.async.symbols[l.check.GetSymbolOfDeclaration(binding)]+" = "+value)
	l.line(binding, "}")
	return true
}

func (l *lowerer) asyncDrain(context string) []string {
	if !l.asyncValues {
		return nil
	}
	return []string{"    __ts_async.RunJobs(" + context + ")", "    __ts_async.ReportUnhandled(" + context + ")"}
}
