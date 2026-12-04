package main

import (
	"fmt"

	"github.com/microsoft/TypeScript/tsc/internal/ast"
	"github.com/microsoft/TypeScript/tsc/internal/checker"
)

type scalarKind uint8

const (
	scalarUndefined scalarKind = 1 << iota
	scalarNull
	scalarNumber
	scalarString
	scalarBoolean
)

func scalarKinds(t *checker.Type) scalarKind {
	if t == nil {
		return 0
	}
	flags := t.Flags()
	switch {
	case flags&checker.TypeFlagsEnumLike != 0:
		return 0
	case flags&checker.TypeFlagsUndefined != 0:
		return scalarUndefined
	case flags&checker.TypeFlagsNull != 0:
		return scalarNull
	case flags&checker.TypeFlagsBooleanLike != 0:
		return scalarBoolean
	case flags&checker.TypeFlagsNumberLike != 0:
		return scalarNumber
	case flags&checker.TypeFlagsStringLike != 0:
		return scalarString
	case flags&checker.TypeFlagsUnion != 0:
		var kinds scalarKind
		for _, member := range t.Types() {
			kind := scalarKinds(member)
			if kind == 0 {
				return 0
			}
			kinds |= kind
		}
		return kinds
	default:
		return 0
	}
}

func taggedScalar(t *checker.Type) bool {
	kinds := scalarKinds(t)
	return kinds&(scalarNull|scalarUndefined) != 0 || kinds&(kinds-1) != 0
}

func allowsUndefined(t *checker.Type) bool {
	if t == nil {
		return false
	}
	if t.Flags()&checker.TypeFlagsUndefined != 0 {
		return true
	}
	if t.Flags()&checker.TypeFlagsUnion != 0 {
		for _, member := range t.Types() {
			if member.Flags()&checker.TypeFlagsUndefined != 0 {
				return true
			}
		}
	}
	return false
}

func (l *lowerer) scalarOperation(name string) string {
	l.scalarValues = true
	return "__ts_values." + name
}

func (l *lowerer) scalarValue(node *ast.Node) string {
	if l.scalarNeedsTag(node) {
		return l.expressionWithTag(node, true)
	}
	typ := l.check.GetTypeAtLocation(node)
	var name string
	switch scalarKinds(typ) {
	case scalarNumber:
		name = "Number"
	case scalarString:
		if l.nativeText {
			for node.Kind == ast.KindParenthesizedExpression {
				node = node.Expression()
			}
			if node.Kind == ast.KindStringLiteral || node.Kind == ast.KindNoSubstitutionTemplateLiteral {
				return l.scalarOperation("String") + "(" + l.stringLiteral(node) + ")"
			}
			return l.fail(node, "native.string_value_bridge", "boxing native text as a JavaScript string requires the managed UTF-16 bridge")
		}
		name = "String"
	case scalarBoolean:
		name = "Boolean"
	default:
		if l.functionValueType(typ) {
			return l.closureValueExpression(node)
		}
		return l.fail(node, "scalar.representation", "no checked scalar representation for "+l.check.TypeToString(typ))
	}
	return l.scalarOperation(name) + "(" + l.expression(node) + ")"
}

func (l *lowerer) valueFor(node *ast.Node, expected *checker.Type) string {
	if l.valueTagged(expected) {
		return l.scalarValue(node)
	}
	return l.expression(node)
}

func (l *lowerer) scalarNeedsTag(node *ast.Node) bool {
	if l.asyncPlannedValue(node) != "" {
		return true
	}
	if node.Kind == ast.KindIdentifier && l.exceptions != nil && l.exceptions.catches[l.check.GetSymbolAtLocation(node)] {
		return true
	}
	if l.nativeText {
		return false
	}
	typ := l.check.GetTypeAtLocation(node)
	if l.valueTagged(typ) {
		return true
	}
	switch node.Kind {
	case ast.KindIdentifier:
		return l.bindingTagged(l.check.GetSymbolAtLocation(node))
	case ast.KindCallExpression:
		callee := node.Expression()
		return l.numericArrays && scalarKinds(typ) == scalarNumber && !l.closureImportedCallee(callee) &&
			(l.closureDeclaredCallee(callee) != nil || l.functionValueType(l.check.GetTypeAtLocation(callee)) || l.closureCalleeIsClosure(callee))
	case ast.KindPropertyAccessExpression:
		if l.classMember(node) {
			return true
		}
		if l.managedValueType(l.check.GetTypeAtLocation(node.Expression())) {
			return true
		}
		if access := l.stringAccess(node); access.receiver != nil &&
			(access.optional || access.managed.node != nil || l.isSelectedOptionalCall(access.receiver)) {
			return true
		}
		property := l.check.GetSymbolAtLocation(node.Name())
		return l.scalarSlot(property) || l.valueTagged(l.declaredType(property))
	case ast.KindElementAccessExpression:
		if l.arrayMember(node) {
			return !l.arrayLengthAccess(node)
		}
		if member := l.managedMember(node); member.node != nil {
			return true
		}
		access := l.stringAccess(node)
		return access.receiver != nil &&
			(access.optional || access.key != nil || access.managed.node != nil || l.isSelectedOptionalCall(access.receiver))
	case ast.KindParenthesizedExpression, ast.KindSatisfiesExpression:
		return l.scalarNeedsTag(node.Expression())
	case ast.KindAsExpression, ast.KindTypeAssertionExpression:
		return ast.IsConstTypeReference(node.Type()) && l.scalarNeedsTag(node.Expression())
	case ast.KindConditionalExpression:
		conditional := node.AsConditionalExpression()
		return scalarKinds(typ) != 0 && (l.scalarNeedsTag(conditional.WhenTrue) || l.scalarNeedsTag(conditional.WhenFalse))
	case ast.KindBinaryExpression:
		if scalarKinds(typ) == 0 {
			return false
		}
		binary := node.AsBinaryExpression()
		switch binary.OperatorToken.Kind {
		case ast.KindCommaToken:
			return l.scalarNeedsTag(binary.Right)
		case ast.KindQuestionQuestionToken:
			return l.scalarNeedsTag(binary.Left)
		case ast.KindAmpersandAmpersandToken, ast.KindBarBarToken:
			return l.scalarLogicalOperands(binary.Left, binary.Right)
		}
	}
	return false
}

func (l *lowerer) scalarLogicalOperands(left, right *ast.Node) bool {
	leftType := l.check.GetTypeAtLocation(left)
	rightType := l.check.GetTypeAtLocation(right)
	return l.checkedValueType(leftType) && l.checkedValueType(rightType) &&
		(scalarKinds(leftType) != scalarBoolean || scalarKinds(rightType) != scalarBoolean || l.scalarNeedsTag(left) || l.scalarNeedsTag(right))
}

func (l *lowerer) checkedValueType(typ *checker.Type) bool {
	return scalarKinds(typ) != 0 || l.managedValueType(typ) || l.promiseValueType(typ)
}

func (l *lowerer) scalarShortCircuit(node, left, right *ast.Node, name string, keepTag bool) string {
	value := l.scalarValue(left)
	if l.arrayNeedsStatements(right) || l.closureValues && l.closureExpressionNeedsStatements(right) {
		result := l.arrayStage(left, l.closureFrameValue(left, value))
		test := l.scalarOperation("ScalarTruthy") + "(" + result + ")"
		if name == "Or" {
			test = "!" + test
		} else if name == "Coalesce" {
			test = l.scalarOperation("Nullish") + "(" + result + ")"
		}
		l.line(node, "if "+test+" {")
		l.line(right, result+" = "+l.closureFrameValue(right, l.scalarValue(right)))
		l.line(node, "}")
		if keepTag {
			return result
		}
		return l.scalarProjection(node, result)
	}
	operation := l.scalarOperation(name)
	resultType := l.scalarOperation("Value")
	rightValue := l.scalarValue(right)
	index := len(l.bodies)
	l.bodies = append(l.bodies, []emittedLine{{l.span(right), "return " + rightValue}})
	result := fmt.Sprintf("%s(%s, () -> %s {\x00%d\x00})", operation, value, resultType, index)
	if keepTag {
		return result
	}
	return l.scalarProjection(node, result)
}

func (l *lowerer) scalarProjection(node *ast.Node, value string) string {
	switch scalarKinds(l.check.GetTypeAtLocation(node)) {
	case scalarNumber:
		return l.scalarOperation("NumberProjection") + "(" + value + ")"
	case scalarString:
		if l.nativeText {
			return l.fail(node, "native.string_value_bridge", "reading a JavaScript string as native text requires the managed UTF-16 bridge")
		}
		return l.scalarOperation("StringRef") + "(" + value + ")"
	case scalarBoolean:
		return "((" + value + ").number != 0.0)"
	default:
		return value
	}
}

func (l *lowerer) declaredType(symbol *ast.Symbol) *checker.Type {
	if symbol == nil {
		return nil
	}
	if symbol.Flags()&ast.SymbolFlagsAlias != 0 {
		symbol = l.check.GetAliasedSymbol(symbol)
	}
	return l.check.GetTypeOfSymbol(symbol)
}

func (l *lowerer) assignmentTarget(node *ast.Node) string {
	switch node.Kind {
	case ast.KindIdentifier:
		return l.reference(node)
	case ast.KindPropertyAccessExpression:
		if node.Flags&ast.NodeFlagsOptionalChain == 0 && !authoredOptionalField(l.check.GetSymbolAtLocation(node.Name())) {
			return l.expression(node.Expression()) + "." + l.name(node.Name())
		}
	case ast.KindParenthesizedExpression:
		return l.assignmentTarget(node.Expression())
	}
	return l.expression(node)
}

func (l *lowerer) scalarSlot(property *ast.Symbol) bool {
	if l.nativeText || !authoredOptionalField(property) {
		return false
	}
	for _, declaration := range property.Declarations() {
		if declaration.Kind != ast.KindPropertySignature || scalarKinds(l.check.GetTypeAtLocation(declaration.Type())) == 0 {
			return false
		}
	}
	return true
}

func (l *lowerer) assignment(left, right *ast.Node) string {
	if l.nativeText {
		if place := l.optionalPlace(left); place != nil {
			return l.optionPlaceText(place) + " = " + l.optionValue(right)
		}
	}
	for left.Kind == ast.KindParenthesizedExpression {
		left = left.Expression()
	}
	if l.classMember(left) {
		return l.classMemberWrite(left, right)
	}
	if l.arrayLengthAccess(left) {
		return l.arrayWriteLength(left, right)
	}
	if left.Kind == ast.KindPropertyAccessExpression && l.arrayMember(left) {
		return l.fail(left, "array.property_write", "managed array writes require an index or the length property")
	}
	if left.Kind == ast.KindIdentifier {
		symbol := l.check.GetSymbolAtLocation(left)
		if l.closureValues {
			if binding := l.capturedBinding(symbol); binding != nil && binding.cell {
				return l.closureWrite(left, symbol, binding, l.closureArgumentValue(right))
			}
		}
		if l.arrayNumberBinding(symbol) {
			return l.assignmentTarget(left) + " = " + l.scalarValue(right)
		}
		if l.managedValueType(l.declaredType(symbol)) {
			return l.assignmentTarget(left) + " = " + l.rootBinding(left, symbol, l.scalarValue(right))
		}
		if l.promiseValueType(l.declaredType(symbol)) || l.closureArrayElements(l.declaredType(symbol)) != nil {
			return l.assignmentTarget(left) + " = " + l.closureFrameValue(left, l.scalarValue(right))
		}
		if l.closureValues {
			if l.functionValueType(l.declaredType(symbol)) {
				return l.assignmentTarget(left) + " = " + l.closureFrameValue(left, l.closureValueExpression(right))
			}
		}
	}
	if l.closureValues && left.Kind == ast.KindElementAccessExpression && l.closureArrayElements(l.check.GetTypeAtLocation(left.AsElementAccessExpression().Expression)) != nil {
		return l.closureArrayWrite(left, right)
	}
	if left.Kind == ast.KindPropertyAccessExpression && l.managedValueType(l.check.GetTypeAtLocation(left.Expression())) {
		return "__ts_objects.SetRecordField(__ts_execution, " + l.scalarValue(left.Expression()) + ", " +
			l.recordKey(left.Name()) + ", " + l.scalarValue(right) + ")"
	}
	if left.Kind == ast.KindPropertyAccessExpression && l.scalarSlot(l.check.GetSymbolAtLocation(left.Name())) {
		return l.expression(left.Expression()) + "." + l.name(left.Name()) + " = " + l.scalarOperation("Present") + "(" + l.scalarValue(right) + ")"
	}
	return l.assignmentTarget(left) + " = " + l.valueFor(right, l.check.GetContextualType(right, 0))
}

func (l *lowerer) propertyPresence(node, key, record *ast.Node) string {
	if l.managedValueType(l.check.GetTypeAtLocation(record)) {
		name := l.managedStringKey(key)
		object := l.scalarValue(record)
		span := l.span(node)
		present := l.scopedValue([]emittedLine{
			{l.span(key), "__ts_presence_key := " + name},
			{l.span(record), "__ts_presence_object := " + object},
			{span, "return " + l.scalarOperation("Boolean") + "(__ts_objects.GetOwnOrInherited(__ts_presence_object, __ts_presence_key).present)"},
		})
		return l.scalarProjection(node, present)
	}
	if key.Kind != ast.KindStringLiteral {
		return l.unsupported(node, "computed_member_presence")
	}
	property := l.check.GetPropertyOfType(l.check.GetTypeAtLocation(record), key.Text())
	if l.scalarSlot(property) {
		declaration := property.Declarations()[0]
		return l.expression(record) + "." + l.name(declaration.Name()) + ".present"
	}
	return l.unsupported(node, "member_presence")
}
