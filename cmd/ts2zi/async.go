package main

import (
	"fmt"
	"strings"

	"github.com/microsoft/TypeScript/tsc/internal/ast"
)

type asyncField struct {
	name    string
	typ     string
	pointer string
}

type asyncCell struct {
	field     string
	parameter int
}

type asyncActivation struct {
	cells   []asyncCell
	name    string
	step    string
	layout  string
	fields  []asyncField
	symbols map[*ast.Symbol]string
	count   int
	states  map[*ast.Node]int
	ranges  map[*ast.Node][2]int
	inner   map[*ast.Node]bool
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
		return value + ".number"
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
		name:    fmt.Sprintf("__ts_activation_%d", plan.id),
		step:    name + "__ts_step",
		layout:  fmt.Sprintf("__ts_activation_layout_%d", plan.id),
		symbols: make(map[*ast.Symbol]string),
		states:  make(map[*ast.Node]int),
		ranges:  make(map[*ast.Node][2]int),
		inner:   make(map[*ast.Node]bool),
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
			binding.root = true
			parameter := -1
			for index, candidate := range decl.Parameters() {
				if candidate.Name() == node {
					parameter = index
				}
			}
			activation.cells = append(activation.cells, asyncCell{field, parameter})
		}
	}
	for _, parameter := range decl.Parameters() {
		p := parameter.AsParameterDeclaration()
		if p.Initializer != nil || p.QuestionToken != nil || p.DotDotDotToken != nil || parameter.Name().Kind != ast.KindIdentifier {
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
	var visit func(*ast.Node, bool) bool
	visit = func(child *ast.Node, finally bool) bool {
		if l.err != nil {
			return true
		}
		if ast.IsFunctionLike(child) {
			return false
		}
		if _, condition := activation.states[child]; condition {
			return false
		}
		first := activation.count + 1
		if condition := asyncCondition(child); condition != nil {
			if operand := awaitOperand(condition); operand != nil && !containsAwait(operand) {
				if finally {
					l.fail(condition, "lower.async.await_position", "await inside finally requires a saved pending completion")
					return true
				}
				activation.count++
				activation.states[condition] = activation.count
			}
		}
		if operand := asyncAwaitStatement(child); operand != nil && !containsAwait(operand) {
			if finally {
				l.fail(child, "lower.async.await_position", "await inside finally requires a saved pending completion")
				return true
			}
			activation.count++
			activation.states[child] = activation.count
		} else if child.Kind == ast.KindAwaitExpression {
			l.fail(child, "lower.async.await_position", "await inside this expression requires a saved resume point")
			return true
		} else if child.Kind == ast.KindTryStatement {
			statement := child.AsTryStatement()
			visit(statement.TryBlock, finally)
			if statement.CatchClause != nil {
				visit(statement.CatchClause, finally)
			}
			if statement.FinallyBlock != nil {
				visit(statement.FinallyBlock, true)
			}
		} else {
			child.ForEachChild(func(grandchild *ast.Node) bool { return visit(grandchild, finally) })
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
		}
		return
	}
	node.ForEachChild(func(child *ast.Node) bool { return visit(child, false) })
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
	l.line(decl, fmt.Sprintf("__ts_offsets: [%d]s64 = .[%s]", len(offsets), strings.Join(offsets, ", ")))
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
	cellParameters := make(map[int]bool)
	for _, cell := range activation.cells {
		value, initialized := l.scalarOperation("Undefined")+"()", "false"
		if cell.parameter >= 0 {
			value, initialized = l.closureArgumentValueFromFrame(decl.Parameters()[cell.parameter], cell.parameter), "true"
			cellParameters[cell.parameter] = true
		}
		l.line(decl, "__ts_activation."+cell.field+" = "+l.closuresOperation("CellNew")+"(__ts_execution, "+value+", "+initialized+")")
	}
	for index, parameter := range decl.Parameters() {
		if cellParameters[index] {
			continue
		}
		access := fmt.Sprintf("frame.arguments[%d]", index)
		symbol := l.check.GetSymbolOfDeclaration(parameter)
		storage := l.declaredType(symbol)
		if l.functionValueType(storage) || l.closureObjectType(storage) {
			l.line(parameter, activation.symbols[symbol]+" = "+access)
			continue
		}
		l.line(parameter, activation.symbols[symbol]+" = "+l.asyncProject(access, symbol))
	}
	l.line(decl, "output.value = "+l.asyncImport()+".Start(__ts_execution, *__ts_activation.header, "+activation.step+")")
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
	l.beginEntryHandler(decl, "<<output", "return", l.scalarOperation("Value"), l.closureArgumentValue,
		[]string{"output.value = __ts_result", "output.kind = .Normal", "return"})
	l.line(decl, "__ts_resuming := __ts_activation.header.state != 0")
	priorAsync := l.async
	l.async = activation
	if body := decl.Body(); body.Kind == ast.KindBlock {
		for _, statement := range body.Statements() {
			if l.err != nil {
				break
			}
			l.statement(statement)
		}
	} else if _, ok := activation.states[body]; ok {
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
	if state, ok := a.states[node]; ok {
		l.asyncAwait(node, state, a)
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
		if state, ok := l.async.states[initializer]; ok {
			l.asyncAwait(initializer, state, l.async)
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
		if state, ok := l.async.states[step]; ok {
			l.asyncAwait(step, state, l.async)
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
	if state, ok := l.async.states[node]; ok {
		guard += " || " + l.asyncInRange([2]int{state, state})
	}
	l.line(node, "if "+guard+" {")
}

func (l *lowerer) asyncTest(condition *ast.Node) string {
	if state, ok := l.async.states[condition]; ok {
		l.asyncSuspend(condition, awaitOperand(condition), state)
		return l.scalarOperation("ScalarTruthy") + "(job.input.value)"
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

func (l *lowerer) asyncAwait(node *ast.Node, state int, a *asyncActivation) {
	l.asyncSuspend(node, asyncAwaitStatement(node), state)
	list := node
	if node.Kind == ast.KindVariableStatement {
		list = node.AsVariableStatement().DeclarationList
	}
	if list.Kind == ast.KindVariableDeclarationList {
		binding := list.AsVariableDeclarationList().Declarations.Nodes[0]
		symbol := l.check.GetSymbolOfDeclaration(binding)
		if captured := l.capturedBinding(symbol); captured != nil && captured.cell {
			l.line(node, l.closuresOperation("CellInitialize")+"("+a.symbols[symbol]+", job.input.value)")
		} else {
			l.line(node, a.symbols[symbol]+" = "+l.asyncProject("job.input.value", symbol))
		}
		return
	}
	if node.Kind == ast.KindReturnStatement || node.Parent != nil && ast.IsFunctionLike(node.Parent) && node.Parent.Body() == node {
		if l.intercepting(pendingReturn) != nil {
			l.handler.slot = true
			l.line(node, "__ts_result = job.input.value")
			l.route(node, pendingReturn, "", "")
			return
		}
		l.line(node, "output.value = job.input.value")
		l.line(node, "output.kind = .Normal")
		l.line(node, "return")
		return
	}
	expression := node
	if node.Kind == ast.KindExpressionStatement {
		expression = node.Expression()
	}
	expression = unwrapParens(expression)
	if expression.Kind == ast.KindBinaryExpression {
		target := unwrapParens(expression.AsBinaryExpression().Left)
		symbol := l.check.GetSymbolAtLocation(target)
		if write := l.closureWrite(target, symbol, l.capturedBinding(symbol), "job.input.value"); write != "" {
			l.line(node, write)
		} else {
			l.line(node, l.reference(target)+" = "+l.asyncProject("job.input.value", symbol))
		}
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

func (l *lowerer) asyncCatchEntry(clause *ast.Node) string {
	if l.async == nil {
		return ""
	}
	span, ok := l.async.ranges[clause]
	if !ok {
		return ""
	}
	return " || (__ts_resuming && " + l.asyncInRange(span) + ")"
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
