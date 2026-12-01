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
		l.startModification(node)
		defer func() { l.genericTypes = nil }()
		statements = statements[1:]
	} else if len(node.TypeParameters()) != 0 {
		l.startGeneric(node)
		defer func() { l.genericTypes = nil }()
	}
	signature := l.procedureSignature(node, true)
	if predicate == nil && len(node.TypeParameters()) != 0 {
		l.checkModificationBindings(node)
	}
	if predicate != nil {
		l.checkModificationBindings(node)
		modification = " #modify (" + l.expression(predicate) + ")"
	}
	if spec, exported := l.programExports[node]; exported {
		l.line(spec.declaration, "#program_export "+quoteZiran(spec.name))
	}
	l.line(node, l.declaredName(node.Name())+" :: "+signature+modification+" {")
	for _, statement := range statements {
		l.statement(statement)
	}
	l.line(decl.Body, "}")
}

func (l *lowerer) procedureType(node *ast.Node) string {
	if l.globals == "" || len(node.TypeParameters()) != 0 {
		return l.unsupported(node, "procedure_type")
	}
	signature := l.procedureSignature(node, false)
	if l.check.GetReturnTypeOfSignature(l.check.GetSignatureFromDeclaration(node)).Flags()&checker.TypeFlagsVoid != 0 {
		signature += " -> void"
	}
	return "#type " + signature
}

func (l *lowerer) procedureSignature(node *ast.Node, allowDefault bool) string {
	prior := l.genericInputs
	l.genericInputs = allowDefault && len(node.TypeParameters()) > 0
	defer func() { l.genericInputs = prior }()
	params := make([]string, 0, len(node.Parameters()))
	for _, param := range node.Parameters() {
		p := param.AsParameterDeclaration()
		if p.DotDotDotToken != nil || (p.QuestionToken != nil && p.Type == nil) {
			return l.unsupported(param, "parameter")
		}
		var typ string
		if p.Type != nil {
			typ = l.typeNode(p.Type)
		} else {
			typ = l.resolvedType(param, l.check.GetTypeAtLocation(param))
		}
		if p.QuestionToken != nil {
			typ = l.optionType(typ)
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
	if typ := node.Type(); typ != nil {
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
	if l.globals == "" || len(node.TypeParameters()) != 0 || node.ModifierFlags()&ast.ModifierFlagsAsync != 0 {
		return l.unsupported(node, "procedure_literal")
	}
	signature := l.procedureSignature(node, false)
	var lines []emittedLine
	previous, steps := l.body, l.steps
	l.body, l.steps = &lines, nil
	body := node.Body()
	if body.Kind == ast.KindBlock {
		l.blockContents(body)
	} else if l.check.GetReturnTypeOfSignature(l.check.GetSignatureFromDeclaration(node)).Flags()&checker.TypeFlagsVoid != 0 {
		l.expressionStatement(body)
	} else {
		l.line(body, "return "+l.expression(body))
	}
	l.body, l.steps = previous, steps
	index := len(l.bodies)
	l.bodies = append(l.bodies, lines)
	return fmt.Sprintf("%s {\x00%d\x00}", signature, index)
}

func (l *lowerer) variables(node *ast.Node, global bool) {
	l.variableList(node.AsVariableStatement().DeclarationList, global)
}

func (l *lowerer) variableList(list *ast.Node, global bool) {
	if !l.varScope(list) {
		return
	}
	for _, decl := range list.AsVariableDeclarationList().Declarations.Nodes {
		if l.lowerRunBinding(decl, global && list.Flags&ast.NodeFlagsConst != 0) {
			continue
		}
		if decl.Initializer() == nil {
			l.uninitializedBinding(decl, global)
			continue
		}
		name := l.declaredName(decl.Name())
		if global && l.globals != "" && list.Flags&ast.NodeFlagsConst != 0 && decl.Type() == nil && nativeNumericConstant(decl.Initializer()) {
			l.line(decl, name+" :: "+l.expression(decl.Initializer())+";")
			continue
		}
		if !global {
			name = l.binding(decl.Name())
		}
		if !global && decl.Type() == nil && containsUndefined(l.check.GetTypeAtLocation(decl.Name())) {
			if place := l.optionalPlace(decl.Initializer()); place != nil {
				if l.optionalBindings == nil {
					l.optionalBindings = make(map[*ast.Symbol]bool)
				}
				l.optionalBindings[l.check.GetSymbolAtLocation(decl.Name())] = true
				l.line(decl, name+" := "+l.optionPlaceText(place))
				continue
			}
		}
		var typ string
		if decl.Type() != nil {
			typ = l.typeNode(decl.Type())
		} else if l.globals != "" && !global {
			l.line(decl, name+" := "+l.expression(decl.Initializer()))
			continue
		} else {
			typ = l.resolvedType(decl, l.check.GetTypeAtLocation(decl.Name()))
		}
		end := ""
		if global {
			end = ";"
		}
		l.line(decl, name+": "+typ+" = "+l.expression(decl.Initializer())+end)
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
	if l.check.GetTypeAtLocation(node).Flags()&checker.TypeFlagsBooleanLike == 0 {
		return l.fail(node, "lower.truthiness", "native condition requires a boolean")
	}
	return l.expression(node)
}

func (l *lowerer) statement(node *ast.Node) {
	if l.err != nil {
		return
	}
	switch node.Kind {
	case ast.KindBlock:
		l.line(node, "{")
		l.blockContents(node)
		l.line(node, "}")
	case ast.KindVariableStatement:
		l.variables(node, false)
	case ast.KindReturnStatement:
		if value := node.Expression(); value != nil {
			l.line(node, "return "+l.expression(value))
		} else {
			l.line(node, "return")
		}
	case ast.KindTryStatement:
		l.nativeFinally(node)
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
		l.line(node, "while "+l.loopLabel()+l.condition(node.Expression())+" {")
		l.loopBody(node.Statement(), loopStep{})
		l.line(node, "}")
	case ast.KindForStatement:
		l.forStatement(node)
	case ast.KindForOfStatement:
		l.forOfStatement(node)
	case ast.KindExpressionStatement:
		l.expressionStatement(node.Expression())
	case ast.KindBreakStatement, ast.KindContinueStatement:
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
	if l.globals == "" || s.AwaitModifier != nil || s.Initializer.Kind != ast.KindVariableDeclarationList || s.Initializer.Flags&(ast.NodeFlagsLet|ast.NodeFlagsConst) == 0 {
		l.unsupported(node, "for_of")
		return
	}
	values := l.expression(s.Expression)
	name := l.binding(s.Initializer.AsVariableDeclarationList().Declarations.Nodes[0].Name())
	l.line(node, "{")
	if !persistentPlace(s.Expression) {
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

func persistentPlace(node *ast.Node) bool {
	switch node.Kind {
	case ast.KindIdentifier:
		return true
	case ast.KindParenthesizedExpression, ast.KindPropertyAccessExpression, ast.KindElementAccessExpression:
		return persistentPlace(node.Expression())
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
			l.line(node, l.expression(operand)+" += 1")
			return
		case ast.KindMinusMinusToken:
			l.line(node, l.expression(operand)+" -= 1")
			return
		}
	}
	if node.Kind == ast.KindBinaryExpression {
		b := node.AsBinaryExpression()
		if b.OperatorToken.Kind == ast.KindEqualsToken {
			if place := l.optionalPlace(b.Left); place != nil {
				l.line(node, l.optionPlaceText(place)+" = "+l.optionValue(b.Right))
				return
			}
		}
		switch b.OperatorToken.Kind {
		case ast.KindEqualsToken, ast.KindPlusEqualsToken, ast.KindMinusEqualsToken, ast.KindAsteriskEqualsToken, ast.KindSlashEqualsToken:
			l.line(node, l.expression(b.Left)+" "+scanner.TokenToString(b.OperatorToken.Kind)+" "+l.expression(b.Right))
			return
		}
	}
	if node.Kind == ast.KindCallExpression {
		callee := node.Expression()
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
		if l.check.GetTypeAtLocation(node).Flags()&checker.TypeFlagsVoid == 0 {
			text = "unused " + text
		}
		l.line(node, text)
		return
	}
	if l.discardedValue(node) {
		return
	}
	l.unsupported(node, "expression_statement")
}
