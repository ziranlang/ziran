package main

import (
	"fmt"
	"strings"

	"github.com/microsoft/TypeScript/tsc/internal/ast"
	"github.com/microsoft/TypeScript/tsc/internal/checker"
)

type stringAccess struct {
	receiver    *ast.Node
	key         *ast.Node
	optional    bool
	nativeCount bool
	managed     managedAccess
}

func (l *lowerer) stringAccess(node *ast.Node) stringAccess {
	if l.nativeText {
		if node.Kind != ast.KindPropertyAccessExpression {
			return stringAccess{}
		}
		property := node.AsPropertyAccessExpression()
		if property.Name().Text() != "length" {
			return stringAccess{}
		}
		kinds := scalarKinds(l.check.GetTypeAtLocation(property.Expression))
		if kinds&scalarString == 0 || kinds & ^(scalarString|scalarNull|scalarUndefined) != 0 {
			return stringAccess{}
		}
		return stringAccess{receiver: property.Expression, nativeCount: true}
	}
	var access stringAccess
	switch node.Kind {
	case ast.KindPropertyAccessExpression:
		if node.Name().Text() != "length" {
			return stringAccess{}
		}
		property := node.AsPropertyAccessExpression()
		access = stringAccess{receiver: property.Expression, optional: property.QuestionDotToken != nil}
	case ast.KindElementAccessExpression:
		element := node.AsElementAccessExpression()
		access = stringAccess{receiver: element.Expression, optional: element.QuestionDotToken != nil}
		if !directLengthKey(element.ArgumentExpression) {
			access.key = element.ArgumentExpression
		}
	default:
		return stringAccess{}
	}
	kinds := scalarKinds(l.check.GetTypeAtLocation(access.receiver))
	if kinds&scalarString == 0 || kinds & ^(scalarString|scalarNull|scalarUndefined) != 0 {
		return stringAccess{}
	}
	continuation := false
	if node.Flags&ast.NodeFlagsOptionalChain != 0 && !access.optional {
		access.managed = l.managedMember(access.receiver)
		continuation = access.managed.node != nil || l.knownOptionalCall(access.receiver) || l.isSelectedOptionalCall(access.receiver)
		if !continuation {
			return stringAccess{}
		}
	}
	if access.key != nil && !l.stringIndexKey(access.key) {
		return stringAccess{}
	}
	return access
}

func directLengthKey(node *ast.Node) bool {
	return (node.Kind == ast.KindStringLiteral || node.Kind == ast.KindNoSubstitutionTemplateLiteral) && node.Text() == "length"
}

func (l *lowerer) stringIndexKey(node *ast.Node) bool {
	switch node.Kind {
	case ast.KindParenthesizedExpression:
		return l.stringIndexKey(node.Expression())
	case ast.KindBinaryExpression:
		sequence := node.AsBinaryExpression()
		if sequence.OperatorToken.Kind == ast.KindCommaToken {
			return l.stringIndexKey(sequence.Right)
		}
	case ast.KindConditionalExpression:
		conditional := node.AsConditionalExpression()
		return l.stringIndexKey(conditional.WhenTrue) && l.stringIndexKey(conditional.WhenFalse)
	case ast.KindStringLiteral, ast.KindNoSubstitutionTemplateLiteral:
		return node.Text() == "length" || strings.Trim(node.Text(), "0123456789") == ""
	}
	return scalarKinds(l.check.GetTypeAtLocation(node)) == scalarNumber && !l.scalarNeedsTag(node)
}

func (l *lowerer) lowerStringAccess(node *ast.Node, access stringAccess, keepTag bool) string {
	if access.nativeCount {
		return "cast(float64)(" + l.expression(access.receiver) + ".count)"
	}
	var value string
	switch {
	case access.optional:
		base := l.scalarValue(access.receiver)
		body := l.stringMemberValue(node, "__ts_receiver", access.key)
		value = l.optionalContinuation(node, base, body)
	case access.managed.node != nil:
		value = l.managedPropertyChain(access.managed, func(receiver string) string {
			return l.stringMemberValue(node, receiver, access.key)
		})
	case node.Flags&ast.NodeFlagsOptionalChain != 0 && l.isSelectedOptionalCall(access.receiver):
		return l.lowerSelectedOptionalCall(access.receiver, node, access.key, keepTag)
	case access.key == nil:
		return "cast(float64)(" + l.expression(access.receiver) + ").length"
	default:
		value = l.stringMemberValue(node, l.scalarValue(access.receiver), access.key)
	}
	if keepTag {
		return value
	}
	return l.stringAccessProjection(node, access, value)
}

func (l *lowerer) stringAccessProjection(node *ast.Node, access stringAccess, value string) string {
	if access.key != nil && scalarKinds(l.check.GetTypeAtLocation(node)) == scalarString {
		return l.fail(node, "optional.string_index_value", "retain the string index result as a string-or-undefined value or handle its missing case")
	}
	return l.scalarProjection(node, value)
}

func (l *lowerer) stringCharCodeAtCall(node *ast.Node) (string, bool) {
	call := node.AsCallExpression()
	if call.Expression.Kind != ast.KindPropertyAccessExpression {
		return "", false
	}
	property := call.Expression.AsPropertyAccessExpression()
	if property.Name().Text() != "charCodeAt" {
		return "", false
	}
	receiver := property.Expression
	kinds := scalarKinds(l.check.GetTypeAtLocation(receiver))
	if kinds&scalarString == 0 || kinds & ^(scalarString|scalarNull|scalarUndefined) != 0 {
		return "", false
	}
	arguments := call.Arguments.Nodes
	if len(arguments) != 1 {
		return l.fail(node, "string.char_code_at_arity", "charCodeAt requires one index argument"), true
	}
	if l.nativeText {
		index := l.expression(arguments[0])
		if scalarKinds(l.check.GetTypeAtLocation(arguments[0])) == scalarNumber {
			index = "cast(s64)(" + index + ")"
		}
		return "cast(float64)(" + l.expression(receiver) + "[" + index + "])", true
	}
	value := l.scalarOperation("StringCharCodeAt") + "(" + l.scalarValue(receiver) + ", " + l.scalarValue(arguments[0]) + ")"
	return l.scalarProjection(node, value), true
}

func (l *lowerer) stringMemberValue(node *ast.Node, receiver string, key *ast.Node) string {
	if key == nil {
		return l.scalarOperation("StringLengthValue") + "(" + receiver + ")"
	}
	return l.scalarOperation("StringIndex") + "(" + receiver + ", " + l.scalarValue(key) + ", " + l.stringIndexTable(node) + ")"
}

func (l *lowerer) scalarSequence(node, left, right *ast.Node, keepTag bool) string {
	var lines []emittedLine
	previous := l.body
	l.body = &lines
	l.expressionStatement(left)
	l.line(right, "return "+l.scalarValue(right))
	l.body = previous
	value := l.scopedValue(lines)
	if keepTag {
		return value
	}
	return l.scalarProjection(node, value)
}

func (l *lowerer) scopedValue(lines []emittedLine) string {
	index := len(l.bodies)
	l.bodies = append(l.bodies, lines)
	return fmt.Sprintf("%s(() -> %s {\x00%d\x00})", l.scalarOperation("Sequence"), l.scalarOperation("Value"), index)
}

func (l *lowerer) optionalContinuation(node *ast.Node, receiver, body string) string {
	valueType := l.scalarOperation("Value")
	index := len(l.bodies)
	l.bodies = append(l.bodies, []emittedLine{{l.span(node), "return " + body}})
	return fmt.Sprintf("%s(%s, (__ts_receiver: %s) -> %s {\x00%d\x00})", l.scalarOperation("Optional"), receiver, valueType, valueType, index)
}

func (l *lowerer) knownOptionalCall(node *ast.Node) bool {
	return node.Kind == ast.KindCallExpression &&
		node.AsCallExpression().QuestionDotToken != nil &&
		l.moduleFunction(unwrapParens(node.Expression())) != nil
}

func unwrapParens(node *ast.Node) *ast.Node {
	for node.Kind == ast.KindParenthesizedExpression {
		node = node.Expression()
	}
	return node
}

func (l *lowerer) moduleFunction(callee *ast.Node) *ast.Node {
	if callee.Kind != ast.KindIdentifier {
		return nil
	}
	symbol := l.check.GetSymbolAtLocation(callee)
	if symbol == nil {
		return nil
	}
	if symbol.Flags()&ast.SymbolFlagsAlias != 0 {
		symbol = l.check.GetAliasedSymbol(symbol)
	}
	decl := symbol.ValueDeclaration()
	if decl == nil || decl.Kind != ast.KindFunctionDeclaration || decl.Body() == nil {
		return nil
	}
	file := ast.GetSourceFileOfNode(decl)
	if file.IsDeclarationFile || !ast.IsExternalModule(file) {
		return nil
	}
	return decl
}

func (l *lowerer) isSelectedOptionalCall(node *ast.Node) bool {
	if node.Kind != ast.KindCallExpression || node.AsCallExpression().QuestionDotToken == nil ||
		len(node.TypeArguments()) != 0 || l.nativeText {
		return false
	}
	callee := unwrapParens(node.Expression())
	return callee.Kind == ast.KindConditionalExpression && l.selectedCallLeaf(callee)
}

func (l *lowerer) selectedCallLeaf(node *ast.Node) bool {
	target := unwrapParens(node)
	switch target.Kind {
	case ast.KindConditionalExpression:
		choice := target.AsConditionalExpression()
		return l.selectedCallLeaf(choice.WhenTrue) && l.selectedCallLeaf(choice.WhenFalse)
	case ast.KindNullKeyword:
		return true
	case ast.KindIdentifier:
		if l.check.IsUndefinedSymbol(l.check.GetSymbolAtLocation(target)) {
			return true
		}
		if decl := l.moduleFunction(target); decl != nil {
			sig := l.check.GetSignatureFromDeclaration(decl)
			result := l.check.GetReturnTypeOfSignature(sig)
			return len(decl.TypeParameters()) == 0 && (l.checkedValueType(result) || result.Flags()&checker.TypeFlagsVoid != 0)
		}
	}
	return false
}

func (l *lowerer) lowerSelectedOptionalCall(call, result, key *ast.Node, keepTag bool) string {
	var next func(string) string
	if result != call {
		next = func(receiver string) string {
			return l.stringMemberValue(result, receiver, key)
		}
	}
	value := l.selectedCallResult(call, call.Expression(), next)
	if keepTag {
		return value
	}
	return l.stringAccessProjection(result, stringAccess{key: key}, value)
}

func (l *lowerer) selectedCallResult(call, node *ast.Node, next func(string) string) string {
	target := unwrapParens(node)
	if target.Kind == ast.KindConditionalExpression {
		choice := target.AsConditionalExpression()
		return "(ifx " + l.condition(choice.Condition) +
			" then " + l.selectedCallResult(call, choice.WhenTrue, next) +
			" else " + l.selectedCallResult(call, choice.WhenFalse, next) + ")"
	}
	decl := l.moduleFunction(target)
	if decl == nil {
		return l.scalarOperation("Undefined") + "()"
	}
	signature := l.check.GetSignatureFromDeclaration(decl)
	result := l.check.GetReturnTypeOfSignature(signature)
	arguments := l.callArguments(call, signature, true)
	invocation := l.expression(target) + "(" + strings.Join(arguments, ", ") + ")"
	if l.managed != nil {
		invocation = l.managedCall(call, target, decl, arguments)
	}
	value := invocation
	if !l.valueTagged(result) {
		var box string
		switch scalarKinds(result) {
		case scalarNumber:
			box = "Number"
		case scalarString:
			box = "String"
		case scalarBoolean:
			box = "Boolean"
		}
		if box == "" {
			if next != nil {
				return l.unsupported(call, "optional_chain_completion")
			}
			span := l.span(call)
			return l.scopedValue([]emittedLine{{span, invocation}, {span, "return " + l.scalarOperation("Undefined") + "()"}})
		}
		value = l.scalarOperation(box) + "(" + invocation + ")"
	}
	if next != nil {
		return next(value)
	}
	return value
}
