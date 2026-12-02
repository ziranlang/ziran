package main

import (
	"github.com/microsoft/TypeScript/tsc/internal/ast"
	"github.com/microsoft/TypeScript/tsc/internal/checker"
)

func (l *lowerer) optionType(value string) string {
	l.optionalFields = true
	return "__ts_optional.Option(" + value + ")"
}

func authoredOptionalParameter(symbol *ast.Symbol) bool {
	if symbol == nil {
		return false
	}
	decl := symbol.ValueDeclaration()
	return decl != nil && decl.Kind == ast.KindParameter &&
		decl.AsParameterDeclaration().QuestionToken != nil && !ast.GetSourceFileOfNode(decl).IsDeclarationFile
}

func containsUndefined(typ *checker.Type) bool {
	if typ == nil {
		return false
	}
	if typ.Flags()&checker.TypeFlagsUndefined != 0 {
		return true
	}
	if typ.Flags()&checker.TypeFlagsUnion != 0 {
		for _, member := range typ.Types() {
			if member.Flags()&checker.TypeFlagsUndefined != 0 {
				return true
			}
		}
	}
	return false
}

func (l *lowerer) missingOptionalArgument() string {
	if l.nativeText {
		return ".{}"
	}
	return l.scalarOperation("Undefined") + "()"
}

func (l *lowerer) isUndefined(node *ast.Node) bool {
	node = unwrapParens(node)
	return node.Kind == ast.KindIdentifier && l.check.IsUndefinedSymbol(l.check.GetSymbolAtLocation(node))
}

func (l *lowerer) optionalPlace(node *ast.Node) *ast.Node {
	node = unwrapParens(node)
	switch node.Kind {
	case ast.KindIdentifier:
		symbol := l.check.GetSymbolAtLocation(node)
		if authoredOptionalParameter(symbol) || l.optionalBindings[symbol] {
			return node
		}
	case ast.KindPropertyAccessExpression:
		if node.Flags&ast.NodeFlagsOptionalChain == 0 && authoredOptionalField(l.check.GetSymbolAtLocation(node.Name())) {
			return node
		}
	case ast.KindCallExpression:
		if !l.nativeText {
			return nil
		}
		call := node.AsCallExpression()
		if call.Expression.Kind != ast.KindPropertyAccessExpression {
			return nil
		}
		property := call.Expression.AsPropertyAccessExpression()
		name := property.Name().Text()
		if name != "at" && name != "codePointAt" {
			return nil
		}
		receiver := property.Expression
		kinds := scalarKinds(l.check.GetTypeAtLocation(receiver))
		if kinds&scalarString == 0 || kinds&^(scalarString|scalarNull|scalarUndefined) != 0 {
			return nil
		}
		if !l.standardArraySignature(node) {
			return nil
		}
		return node
	}
	return nil
}

func (l *lowerer) optionPlaceText(node *ast.Node) string {
	if node.Kind == ast.KindIdentifier {
		return l.reference(node)
	}
	if node.Kind == ast.KindCallExpression {
		return l.expression(node)
	}
	return l.expression(node.Expression()) + "." + l.name(node.Name())
}

func (l *lowerer) readOption(node *ast.Node) string {
	if containsUndefined(l.check.GetTypeAtLocation(node)) {
		return l.fail(node, "optional.guard", "narrow the optional value with a strict undefined check or use ??")
	}
	return l.optionPlaceText(node) + ".value"
}

func (l *lowerer) optionValue(node *ast.Node) string {
	if l.isUndefined(node) {
		return ".{}"
	}
	if place := l.optionalPlace(node); place != nil {
		return l.optionPlaceText(place)
	}
	if containsUndefined(l.check.GetTypeAtLocation(node)) {
		return l.fail(node, "optional.value", "this expression requires optional value storage")
	}
	return ".{has_value = true, value = " + l.expression(node) + "}"
}

func (l *lowerer) undefinedComparison(node *ast.Node, binary *ast.BinaryExpression) (string, bool) {
	left := l.isUndefined(binary.Left)
	right := l.isUndefined(binary.Right)
	if !left && !right {
		return "", false
	}
	unequal := binary.OperatorToken.Kind == ast.KindExclamationEqualsEqualsToken
	if left && right {
		if unequal {
			return "false", true
		}
		return "true", true
	}
	value := binary.Left
	if left {
		value = binary.Right
	}
	place := l.optionalPlace(value)
	if place == nil {
		return l.fail(node, "optional.comparison", "strict undefined comparison requires optional value storage"), true
	}
	test := l.optionPlaceText(place) + ".has_value"
	if !unequal {
		test = "(!" + test + ")"
	}
	return test, true
}

func (l *lowerer) optionCoalesce(node, left, right *ast.Node) string {
	place := l.optionalPlace(left)
	if place == nil {
		return l.fail(node, "optional.coalesce", "nullish coalescing requires optional value storage")
	}
	if place.Kind == ast.KindPropertyAccessExpression && !stableRecordPlace(place.Expression()) {
		return l.fail(node, "optional.place", "bind the record to a local before reading its optional field")
	}
	field := l.optionPlaceText(place)
	return "(ifx " + field + ".has_value then " + field + ".value else " + l.expression(right) + ")"
}
