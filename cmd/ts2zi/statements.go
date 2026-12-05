package main

import (
	"fmt"
	"strings"

	"github.com/microsoft/TypeScript/tsc/internal/ast"
	"github.com/microsoft/TypeScript/tsc/internal/checker"
	"github.com/microsoft/TypeScript/tsc/internal/scanner"
)

func (l *lowerer) function(node *ast.Node) {
	decl := node.AsFunctionDeclaration()
	if l.closurePlanFor(node) != nil && node.Name() != nil && decl.Body != nil {
		exported := ast.GetCombinedModifierFlags(node)&ast.ModifierFlagsExport != 0
		l.beginClosureEntry(l.closurePlans[node], l.declaredName(node.Name()), exported)
		return
	}
	if node.Name() == nil || decl.Body == nil || decl.AsteriskToken != nil || node.ModifierFlags()&ast.ModifierFlagsAsync != 0 {
		l.unsupported(node, "function")
		return
	}
	l.startLocalBindings()
	predicate := l.modification(node)
	var modification string
	statements := decl.Body.Statements()
	if predicate != nil {
		if len(node.TypeParameters()) == 0 {
			l.fail(predicate, "contract.modify", "modify requires a generic procedure")
			return
		}
		statements = statements[1:]
	}
	if len(node.TypeParameters()) != 0 {
		l.startGeneric(node, predicate != nil)
		defer func() { l.genericTypes = nil }()
	}
	signature := l.procedureSignature(node, true)
	if len(node.TypeParameters()) != 0 {
		l.checkModificationBindings(node)
	}
	if predicate != nil {
		modification = " #modify (" + l.expression(predicate) + ")"
	}
	name := l.declaredName(node.Name())
	bodyName := name
	entry := l.managedEntry(node)
	if entry {
		bodyName = "__ts_body_" + name
	}
	if l.managed != nil {
		context := "__ts_execution: *" + l.scalarOperation("Context")
		if len(node.Parameters()) != 0 {
			context += ", "
		}
		signature = "(" + context + signature[1:]
	}
	if spec, exported := l.programExports[node]; exported {
		l.line(spec.declaration, "#program_export "+quoteZiran(spec.name))
	}
	if l.managed == nil {
		l.preservePointerViews(node, bodyName)
	}
	if member, ok := l.scalarOverloads[node]; ok {
		bodyName = member.name
	}
	l.line(node, l.procedureName(node, bodyName)+" :: "+l.completionSignature(node, signature)+modification+" {")
	prior := l.result
	l.result = l.check.GetReturnTypeOfSignature(l.check.GetSignatureFromDeclaration(node))
	defer func() { l.result = prior }()
	outer := l.body
	var lines []emittedLine
	if l.managed != nil {
		l.body = &lines
		l.frame = &managedFrame{bindings: make(map[*ast.Symbol]int)}
		for _, parameter := range node.Parameters() {
			symbol := l.check.GetSymbolOfDeclaration(parameter)
			if l.managedValueType(l.declaredType(symbol)) {
				l.line(parameter, "unused "+l.rootBinding(parameter, symbol, l.reference(parameter.Name())))
			}
		}
	}
	l.beginHandler(node, signature)
	if !entry && !l.adaptedEntry(node) {
		l.guardModuleEntry(node, "__ts_execution")
	}
	for _, statement := range statements {
		l.statement(statement)
	}
	l.implicitReturn(node)
	l.endHandler(node)
	if l.managed != nil {
		l.body = outer
		l.line(node, fmt.Sprintf("__ts_frame := __ts_objects.OpenProcedureFrame(__ts_execution, %d)", l.frame.slots))
		l.line(node, "defer __ts_objects.CloseValueFrame(__ts_execution, __ts_frame)")
		for _, line := range lines {
			l.writeLine(line)
		}
		l.frame = nil
	}
	l.line(decl.Body, "}")
	if entry {
		l.emitManagedEntry(node, name)
	}
	l.entryAdapter(node, name, signature)
}

func (l *lowerer) procedureType(node *ast.Node) string {
	if l.globals == "" && !l.roundTrip || len(node.TypeParameters()) != 0 {
		return l.unsupported(node, "procedure_type")
	}
	signature := l.procedureSignature(node, false)
	if l.check.GetReturnTypeOfSignature(l.check.GetSignatureFromDeclaration(node)).Flags()&checker.TypeFlagsVoid != 0 {
		signature += " -> void"
	}
	return "#type " + l.completionSignature(node, signature)
}

func (l *lowerer) procedureSignature(node *ast.Node, allowDefault bool) string {
	prior := l.genericInputs
	l.genericInputs = allowDefault && len(node.TypeParameters()) > 0
	defer func() { l.genericInputs = prior }()
	params := make([]string, 0, len(node.Parameters()))
	for _, param := range node.Parameters() {
		p := param.AsParameterDeclaration()
		if p.DotDotDotToken != nil {
			return l.unsupported(param, "parameter")
		}
		var typ string
		if p.QuestionToken != nil {
			if l.nativeText && p.Type != nil {
				typ = l.optionType(l.typeNode(p.Type))
			} else {
				storage := l.declaredType(l.check.GetSymbolOfDeclaration(param))
				if !l.valueTagged(storage) {
					return l.unsupported(param, "optional_parameter_type")
				}
				typ = l.resolvedType(param, storage)
			}
		} else if p.Type != nil {
			typ = l.typeNode(p.Type)
		} else {
			typ = l.resolvedType(param, l.check.GetTypeAtLocation(param))
		}
		name := l.name(param.Name())
		if node.Kind != ast.KindFunctionType && node.Kind != ast.KindMethodSignature && node.Kind != ast.KindCallSignature {
			name = l.binding(param.Name())
		}
		value := name + ": " + typ
		if p.Initializer != nil {
			if l.globals == "" || !allowDefault {
				return l.unsupported(p.Initializer, "parameter_default")
			}
			value += " = " + l.expression(p.Initializer)
		}
		params = append(params, value)
	}
	l.genericInputs = false
	result := ""
	if typ := node.Type(); typ != nil && l.globals != "" && typ.Kind == ast.KindTupleType && len(typ.AsTupleTypeNode().Elements.Nodes) > 1 {
		var parts []string
		for _, element := range typ.AsTupleTypeNode().Elements.Nodes {
			parts = append(parts, l.typeNode(element))
		}
		result = strings.Join(parts, ", ")
	} else if typ := node.Type(); typ != nil {
		result = l.typeNode(typ)
	} else {
		signature := l.check.GetSignatureFromDeclaration(node)
		result = l.resolvedType(node, l.check.GetReturnTypeOfSignature(signature))
	}
	if result != "void" {
		result = " -> " + result
	} else {
		result = ""
	}
	return "(" + strings.Join(params, ", ") + ")" + result
}

func (l *lowerer) procedureLiteral(node *ast.Node) string {
	if l.closurePlanFor(node) != nil {
		return l.closureArrow(node)
	}
	if l.managed != nil {
		return l.unsupported(node, "managed_closure")
	}
	if l.globals == "" || len(node.TypeParameters()) != 0 || node.ModifierFlags()&ast.ModifierFlagsAsync != 0 {
		return l.unsupported(node, "procedure_literal")
	}
	signature := l.procedureSignature(node, false)
	var lines []emittedLine
	previous, steps, prior := l.body, l.steps, l.result
	l.body, l.steps = &lines, nil
	handler := l.enterProcedureLiteral()
	l.result = l.check.GetReturnTypeOfSignature(l.check.GetSignatureFromDeclaration(node))
	body := node.Body()
	if body.Kind == ast.KindBlock {
		l.blockContents(body)
		l.implicitReturn(node)
	} else if l.result.Flags()&checker.TypeFlagsVoid != 0 {
		l.expressionStatement(body)
	} else {
		l.line(body, "return "+l.valueFor(body, l.result))
	}
	l.leaveProcedureLiteral(handler)
	l.body, l.steps, l.result = previous, steps, prior
	index := len(l.bodies)
	l.bodies = append(l.bodies, lines)
	return fmt.Sprintf("%s {\x00%d\x00}", signature, index)
}

func (l *lowerer) emptyReturn() string {
	if allowsUndefined(l.result) {
		return "return " + l.scalarOperation("Undefined") + "()"
	}
	return "return"
}

func (l *lowerer) implicitReturn(node *ast.Node) {
	if node.Flags&ast.NodeFlagsHasImplicitReturn != 0 && allowsUndefined(l.result) {
		l.line(node.Body(), l.emptyReturn())
	}
}

func (l *lowerer) variables(node *ast.Node, global bool) {
	l.variableList(node.AsVariableStatement().DeclarationList, global)
}

func (l *lowerer) variableList(list *ast.Node, global bool) {
	if !global && l.asyncVariables(list) {
		return
	}
	if !l.closureValues && !l.varScope(list) {
		return
	}
	for _, decl := range list.AsVariableDeclarationList().Declarations.Nodes {
		if l.lowerRunBinding(decl, global && list.Flags&ast.NodeFlagsConst != 0) ||
			l.lowerCompileBinding(decl, global && list.Flags&ast.NodeFlagsConst != 0) {
			continue
		}
		if l.closureValues {
			if l.closureVariableDeclaration(list, decl) {
				continue
			}
		}
		if decl.Name().Kind == ast.KindArrayBindingPattern {
			l.resultBindings(decl, global)
			continue
		}
		if decl.Initializer() == nil || decl.Type() != nil && l.nativeZeroCall(decl.Initializer()) {
			l.uninitializedBinding(decl, global)
			continue
		}
		name := l.declaredName(decl.Name())
		if global && l.globals != "" && list.Flags&ast.NodeFlagsConst != 0 && decl.Type() == nil &&
			(nativeNumericConstant(decl.Initializer()) || decl.Initializer().Kind == ast.KindStringLiteral ||
				decl.Initializer().Kind == ast.KindNoSubstitutionTemplateLiteral) {
			if text, ok := multilineConstant(decl.Initializer()); ok {
				delimiter := "TEXT"
				for strings.Contains("\n"+text, "\n"+delimiter+"\n") {
					delimiter += "_"
				}
				l.line(decl, name+" :: #string "+delimiter+"\n"+text+delimiter)
				continue
			}
			l.line(decl, name+" :: "+l.expression(decl.Initializer())+";")
			continue
		}
		if !global {
			name = l.binding(decl.Name())
		}
		storage := l.declaredType(l.check.GetSymbolOfDeclaration(decl))
		if l.nativeText && !global && decl.Type() == nil && containsUndefined(storage) {
			if place := l.optionalPlace(decl.Initializer()); place != nil {
				if l.optionalBindings == nil {
					l.optionalBindings = make(map[*ast.Symbol]bool)
				}
				l.optionalBindings[l.check.GetSymbolAtLocation(decl.Name())] = true
				l.line(decl, name+" := "+l.optionPlaceText(place))
				continue
			}
		}
		if l.managedValueType(storage) {
			symbol := l.check.GetSymbolOfDeclaration(decl)
			initializer := l.rootBinding(decl, symbol, l.scalarValue(decl.Initializer()))
			l.line(decl, name+": "+l.scalarOperation("Value")+" = "+initializer)
			continue
		}
		var typ string
		if decl.Type() != nil {
			typ = l.typeNode(decl.Type())
		} else if l.globals != "" && !global {
			l.line(decl, name+" := "+l.valueFor(decl.Initializer(), storage))
			continue
		} else {
			typ = l.resolvedType(decl, l.check.GetTypeAtLocation(decl.Name()))
		}
		end := ""
		if global {
			end = ";"
		}
		if decl.Type() != nil && strings.HasPrefix(typ, "[") {
			l.declaredArray = decl.Initializer()
		}
		l.line(decl, name+": "+typ+" = "+l.valueFor(decl.Initializer(), storage)+end)
		l.declaredArray = nil
	}
}

func nativeNumericConstant(value *ast.Node) bool {
	for value.Kind == ast.KindParenthesizedExpression {
		value = value.Expression()
	}
	if value.Kind == ast.KindPrefixUnaryExpression && value.AsPrefixUnaryExpression().Operator == ast.KindMinusToken {
		value = value.AsPrefixUnaryExpression().Operand
	}
	return value.Kind == ast.KindNumericLiteral || value.Kind == ast.KindBigIntLiteral
}

func (l *lowerer) blockContents(node *ast.Node) {
	if node.Kind == ast.KindBlock {
		for _, statement := range node.Statements() {
			l.statement(statement)
		}
		return
	}
	l.statement(node)
}

func (l *lowerer) condition(node *ast.Node) string {
	kind := scalarKinds(l.check.GetTypeAtLocation(node))
	if kind == scalarBoolean && !l.scalarNeedsTag(node) {
		return l.expression(node)
	}
	if kind != 0 || l.managedValueType(l.check.GetTypeAtLocation(node)) || l.functionValueType(l.check.GetTypeAtLocation(node)) || l.promiseValueType(l.check.GetTypeAtLocation(node)) {
		return l.scalarOperation("ScalarTruthy") + "(" + l.scalarValue(node) + ")"
	}
	return l.fail(node, "lower.truthiness", "condition has no native truthiness representation")
}

func (l *lowerer) statement(node *ast.Node) {
	if l.err != nil || l.asyncStatementHook(node) || l.stageStatement(node) {
		return
	}
	switch node.Kind {
	case ast.KindBlock:
		if l.closureValues {
			l.closureBlockPrologue(node)
		}
		l.line(node, "{")
		l.blockContents(node)
		l.line(node, "}")
	case ast.KindVariableStatement:
		l.variables(node, false)
	case ast.KindFunctionDeclaration:
		if l.closureValues {
			if plan := l.closurePlanFor(node); plan != nil && node.Name() != nil {
				symbol := l.check.GetSymbolAtLocation(node.Name())
				name := l.binding(node.Name())
				value := l.closureArrow(node)
				l.line(node, name+": "+l.closureValueType()+" = "+l.closureFrameValue(node, value))
				_ = symbol
				return
			}
		}
		l.unsupported(node, "statement")
	case ast.KindReturnStatement:
		if l.routeReturn(node) {
			return
		}
		if l.closureEntry != nil {
			l.closureReturnStatement(node, node.Expression())
			return
		}
		if value := node.Expression(); value != nil && l.globals != "" && value.Kind == ast.KindArrayLiteralExpression && l.result != nil &&
			l.result.IsTupleType() && len(value.Elements()) > 1 {
			var parts []string
			for _, element := range value.Elements() {
				parts = append(parts, l.expression(element))
			}
			l.line(node, "return "+strings.Join(parts, ", "))
		} else if value := node.Expression(); value != nil {
			l.line(node, "return "+l.valueFor(value, l.result))
		} else {
			l.line(node, l.emptyReturn())
		}
	case ast.KindThrowStatement:
		l.throwStatement(node)
	case ast.KindTryStatement:
		if !l.exceptionTry(node) {
			l.nativeFinally(node)
		}
	case ast.KindIfStatement:
		s := node.AsIfStatement()
		keyword, condition := "if", ""
		if test, compileTime := l.compileCondition(s.Expression); compileTime {
			keyword, condition = "#if", test
		} else {
			condition = l.condition(s.Expression)
		}
		l.line(node, keyword+" "+condition+" {")
		l.blockContents(s.ThenStatement)
		if s.ElseStatement != nil {
			l.line(s.ElseStatement, "} else {")
			l.blockContents(s.ElseStatement)
		}
		l.line(node, "}")
	case ast.KindWhileStatement:
		if l.closureValues && l.closureExpressionNeedsStatements(node.Expression()) {
			l.closureWhileStatement(node)
			return
		}
		l.line(node, "while "+l.loopLabel()+l.condition(node.Expression())+" {")
		l.loopBody(node.Statement(), loopStep{})
		l.line(node, "}")
	case ast.KindForStatement:
		if l.closureValues && l.closurePerIterationFor(node) {
			l.closureForStatement(node)
			return
		}
		l.forStatement(node)
	case ast.KindForOfStatement:
		l.forOfStatement(node)
	case ast.KindExpressionStatement:
		l.expressionStatement(node.Expression())
	case ast.KindBreakStatement, ast.KindContinueStatement:
		if l.routeLoopExit(node) {
			return
		}
		if node.Label() != nil {
			l.labeledControl(node)
			return
		}
		if node.Kind == ast.KindBreakStatement {
			l.line(node, "break")
		} else {
			l.emitLoopStep(l.steps[len(l.steps)-1], node)
			l.line(node, "continue")
		}
	case ast.KindEmptyStatement:
	default:
		if !l.coreStatement(node) {
			l.unsupported(node, "statement")
		}
	}
}

type loopStep struct {
	expression *ast.Node
	text       string
}

func (l *lowerer) emitLoopStep(step loopStep, source *ast.Node) {
	if step.expression != nil {
		l.expressionStatement(step.expression)
	}
	if step.text != "" {
		l.line(source, step.text)
	}
}

func (l *lowerer) loopBody(body *ast.Node, step loopStep) {
	l.steps = append(l.steps, step)
	l.blockContents(body)
	l.steps = l.steps[:len(l.steps)-1]
}

func (l *lowerer) forStatement(node *ast.Node) {
	s := node.AsForStatement()
	l.line(node, "{")
	if s.Initializer != nil {
		if s.Initializer.Kind == ast.KindVariableDeclarationList {
			l.variableList(s.Initializer, false)
		} else {
			l.expressionStatement(s.Initializer)
		}
	}
	if l.closureValues && s.Condition != nil && l.closureExpressionNeedsStatements(s.Condition) {
		l.line(node, "while "+l.loopLabel()+"true {")
		condition := l.closureDeferredCondition(s.Condition)
		l.flushClosurePending()
		l.line(node, "if !("+condition+") { break }")
		l.line(s.Statement, "{")
		l.loopBody(s.Statement, loopStep{expression: s.Incrementor})
		l.line(s.Statement, "}")
		l.emitLoopStep(loopStep{expression: s.Incrementor}, node)
		l.line(node, "}")
		l.line(node, "}")
		return
	}
	condition := "true"
	if s.Condition != nil {
		condition = l.condition(s.Condition)
	}
	l.line(node, "while "+l.loopLabel()+condition+" {")
	l.line(s.Statement, "{")
	step := loopStep{expression: s.Incrementor}
	l.loopBody(s.Statement, step)
	l.line(s.Statement, "}")
	l.emitLoopStep(step, node)
	l.line(node, "}")
	l.line(node, "}")
}

func (l *lowerer) forOfStatement(node *ast.Node) {
	s := node.AsForInOrOfStatement()
	if l.numericArrayType(l.check.GetTypeAtLocation(s.Expression)) {
		l.arrayForOf(node)
		return
	}
	if l.globals == "" || s.AwaitModifier != nil || s.Initializer.Kind != ast.KindVariableDeclarationList || s.Initializer.Flags&(ast.NodeFlagsLet|ast.NodeFlagsConst) == 0 {
		l.unsupported(node, "for_of")
		return
	}
	values := l.expression(s.Expression)
	name := l.binding(s.Initializer.AsVariableDeclarationList().Declarations.Nodes[0].Name())
	collection := l.check.GetTypeAtLocation(s.Expression)
	// Fixed arrays keep their storage throughout the loop. Resizable native
	// collections need the explicit borrowed view below to reject mutations.
	if !l.closureValues && l.core.pending == "" && l.persistentPlace(s.Expression) &&
		(collection.IsTupleType() || l.nativeArrayType(collection)) {
		l.line(node, "for "+name+": "+values+" {")
		l.loopBody(s.Statement, loopStep{})
		l.line(node, "}")
		return
	}
	l.line(node, "{")
	if !l.persistentPlace(s.Expression) {
		backing := fmt.Sprintf("__ts_iter_%d", l.span(node).Start)
		l.line(s.Expression, backing+" := "+values)
		values = backing
	}
	id := l.span(node).Start
	view := fmt.Sprintf("__ts_view_%d", id)
	index := fmt.Sprintf("__ts_index_%d", id)
	l.line(s.Expression, view+" := "+values+"[:]")
	l.line(node, index+": s64 = 0")
	l.line(node, "while "+l.loopLabel()+index+" < "+view+".count {")
	l.line(node, name+" := "+view+"["+index+"]")
	step := loopStep{text: index + " += 1"}
	l.loopBody(s.Statement, step)
	l.emitLoopStep(step, node)
	l.line(node, "}")
	l.line(node, "}")
}

func (l *lowerer) persistentPlace(node *ast.Node) bool {
	switch node.Kind {
	case ast.KindIdentifier:
		return true
	case ast.KindParenthesizedExpression, ast.KindPropertyAccessExpression, ast.KindElementAccessExpression, ast.KindNonNullExpression:
		return l.persistentPlace(node.Expression())
	case ast.KindCallExpression:
		callee := node.Expression()
		args := node.Arguments()
		if len(args) == 0 || !l.persistentPlace(args[0]) {
			return false
		}
		if l.contractName(callee) == "nativePtrAt" {
			return len(args) == 2
		}
		if !l.isNative(callee) {
			return false
		}
		switch callee.Text() {
		case "nativeAt":
			return len(args) == 2
		case "nativePtrDeref":
			return len(args) == 1
		case "nativeSlice":
			return len(args) <= 3
		}
		return false
	default:
		return false
	}
}

func (l *lowerer) expressionStatement(node *ast.Node) {
	for node.Kind == ast.KindParenthesizedExpression {
		node = node.Expression()
	}
	if node.Kind == ast.KindPostfixUnaryExpression || node.Kind == ast.KindPrefixUnaryExpression {
		var operator ast.Kind
		var operand *ast.Node
		if node.Kind == ast.KindPostfixUnaryExpression {
			u := node.AsPostfixUnaryExpression()
			operator, operand = u.Operator, u.Operand
		} else {
			u := node.AsPrefixUnaryExpression()
			operator, operand = u.Operator, u.Operand
		}
		switch operator {
		case ast.KindPlusPlusToken:
			if l.closureValues && l.closureCompoundUpdate(node, operand, "+", nil) {
				return
			}
			l.line(node, l.expression(operand)+" += 1")
			return
		case ast.KindMinusMinusToken:
			if l.closureValues && l.closureCompoundUpdate(node, operand, "-", nil) {
				return
			}
			l.line(node, l.expression(operand)+" -= 1")
			return
		}
	}
	if node.Kind == ast.KindBinaryExpression {
		b := node.AsBinaryExpression()
		switch b.OperatorToken.Kind {
		case ast.KindEqualsToken:
			l.line(node, l.assignment(b.Left, b.Right))
			return
		case ast.KindPlusEqualsToken, ast.KindMinusEqualsToken, ast.KindAsteriskEqualsToken, ast.KindSlashEqualsToken:
			operator := scanner.TokenToString(b.OperatorToken.Kind)[:1]
			if l.closureValues && l.closureCompoundUpdate(node, b.Left, operator, b.Right) {
				return
			}
			l.line(node, l.expression(b.Left)+" "+scanner.TokenToString(b.OperatorToken.Kind)+" "+l.expression(b.Right))
			return
		case ast.KindPercentEqualsToken, ast.KindBarEqualsToken, ast.KindAmpersandEqualsToken, ast.KindCaretEqualsToken,
			ast.KindLessThanLessThanEqualsToken, ast.KindGreaterThanGreaterThanEqualsToken:
			if l.globals != "" && !l.closureValues {
				l.line(node, l.expression(b.Left)+" "+scanner.TokenToString(b.OperatorToken.Kind)+" "+l.expression(b.Right))
				return
			}
		}
	}
	if node.Kind == ast.KindCallExpression {
		callee := node.Expression()
		if l.contractName(callee) == "nativeUnreachable" {
			if len(node.Arguments()) != 0 || len(node.TypeArguments()) != 0 {
				l.fail(node, "contract.unreachable", "nativeUnreachable takes no arguments or type arguments")
				return
			}
			l.line(node, "unreachable")
			return
		}
		if l.contractName(callee) == "nativeScalarAssign" {
			l.scalarAssignment(node)
			return
		}
		if l.contractName(callee) == "nativePtrSetAt" {
			args := node.Arguments()
			if len(args) != 3 || l.check.GetTypeAtLocation(args[2]).Flags()&checker.TypeFlagsVoid != 0 {
				l.fail(node, "contract.pointer_set", "indexed write requires a non-null pointer to concrete native storage, an index and a value")
				return
			}
			l.line(node, "("+l.expression(args[0])+")["+l.expression(args[1])+"] = "+l.expression(args[2]))
			return
		}
		if l.isNative(callee) && callee.Text() == "nativePtrSet" {
			args := node.Arguments()
			if len(args) != 2 || l.check.GetTypeAtLocation(args[1]).Flags()&checker.TypeFlagsVoid != 0 {
				l.fail(node, "native.pointer_set", "write requires a non-null pointer to concrete native storage and a value")
				return
			}
			l.line(node, "<<"+l.expression(args[0])+" = "+l.expression(args[1]))
			return
		}
		if l.isNative(callee) && callee.Text() == "nativeSet" {
			args := node.Arguments()
			switch len(args) {
			case 2:
				l.line(node, "<<"+l.expression(args[0])+" = "+l.expression(args[1]))
			case 3:
				l.line(node, l.expression(args[0])+"["+l.expression(args[1])+"] = "+l.expression(args[2]))
			default:
				l.fail(node, "native.set_arity", "nativeSet requires a reference and value or a collection, index and value")
			}
			return
		}
		text := l.expression(node)
		if l.closureValues && node.Kind == ast.KindCallExpression {
			text = "unused " + text
		} else if l.check.GetTypeAtLocation(node).Flags()&checker.TypeFlagsVoid == 0 {
			text = "unused " + text
		}
		l.line(node, text)
		return
	}
	if l.closureValues && (l.classNeedsStatements(node) || l.arrayNeedsStatements(node)) {
		l.line(node, "unused "+l.expression(node))
		return
	}
	if l.discardedValue(node) {
		return
	}
	if node.Kind == ast.KindVoidExpression && l.globals != "" && !l.closureValues {
		l.line(node, "unused "+l.expression(node.Expression()))
		return
	}
	l.unsupported(node, "expression_statement")
}

func multilineConstant(value *ast.Node) (string, bool) {
	if value.Kind != ast.KindStringLiteral && value.Kind != ast.KindNoSubstitutionTemplateLiteral {
		return "", false
	}
	text := value.Text()
	return text, strings.HasSuffix(text, "\n") && !strings.ContainsRune(text, '\r') && !strings.ContainsRune(text, 0)
}

func (l *lowerer) resultBindings(decl *ast.Node, global bool) {
	value := decl.Initializer()
	if global || l.globals == "" || value == nil || value.Kind != ast.KindCallExpression || !l.check.GetTypeAtLocation(value).IsTupleType() {
		l.fail(decl, "native.destructuring", "array destructuring takes the results of a native call inside a function")
		return
	}
	var names []string
	for _, element := range decl.Name().AsBindingPattern().Elements.Nodes {
		name := element.Name()
		if element.Kind != ast.KindBindingElement || name == nil || name.Kind != ast.KindIdentifier || element.Initializer() != nil ||
			element.AsBindingElement().DotDotDotToken != nil {
			l.fail(element, "native.destructuring", "each destructured result needs a plain name")
			return
		}
		names = append(names, l.binding(name))
	}
	l.line(decl, strings.Join(names, ", ")+" := "+l.expression(value))
}
