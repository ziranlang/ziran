package main

import (
	"fmt"
	"math"
	"strconv"
	"strings"

	"github.com/microsoft/TypeScript/tsc/internal/ast"
	"github.com/microsoft/TypeScript/tsc/internal/checker"
	"github.com/microsoft/TypeScript/tsc/internal/jsnum"
	"github.com/microsoft/TypeScript/tsc/internal/scanner"
)

func (l *lowerer) expression(node *ast.Node) string {
	return l.expressionWithTag(node, false)
}

func (l *lowerer) expressionWithTag(node *ast.Node, keepTag bool) string {
	if l.err != nil {
		return ""
	}
	if value := l.asyncPlannedValue(node); value != "" {
		if keepTag {
			return value
		}
		return l.closureProject(node, value)
	}
	if value, ok := l.stagedValue(node); ok {
		return value
	}
	if binding := l.namespaceClosureBinding(node); binding != nil {
		value := l.closureCellRead(node, binding.variable, binding)
		if keepTag {
			return value
		}
		return l.closureProject(node, value)
	}
	if typ := l.check.GetTypeAtLocation(node); l.javaScriptArray(typ) && !(l.closureValues && (l.closureArrayElements(typ) != nil || l.closureArrayElements(l.check.GetContextualType(node, 0)) != nil)) {
		return l.arrayLowering(node)
	}
	switch node.Kind {
	case ast.KindNonNullExpression:
		operand := node.Expression()
		if !l.nullableStorage(l.declaredOperandType(operand)) {
			return l.fail(node, "native.non_null", "a non-null assertion requires NativePtr, NativeNullableRef or NativeNullableProcedure storage")
		}
		return l.expression(operand)
	case ast.KindClassExpression:
		return l.classEvaluation(node)
	case ast.KindNewExpression:
		if l.numericArrayType(l.check.GetTypeAtLocation(node)) && l.standardValue(node.Expression(), "Array") {
			return l.constructArray(node)
		}
		return l.constructClass(node)
	case ast.KindThisKeyword:
		return l.classThis(node)
	case ast.KindMetaProperty:
		if node.AsMetaProperty().KeywordToken == ast.KindNewKeyword && l.activeClassConstructor() != nil {
			return "__ts_values.Value.{tag = .Function, reference = cast(*void)frame.newTarget}"
		}
		return l.unsupported(node, "meta_property")
	case ast.KindIdentifier:
		if emitted, ok := l.lowerPreludeRead(node); ok {
			return emitted
		}
		switch l.contractName(node) {
		case "nativeDefined", "nativeTarget", "nativeOS":
			return l.fail(node, "contract.condition", "use the compile-time contract in an if condition")
		case "nativeUnreachable":
			return l.fail(node, "contract.unreachable", "nativeUnreachable requires a standalone statement")
		}
		symbol := l.check.GetSymbolAtLocation(node)
		if l.nativeText && l.optionalPlace(node) != nil {
			return l.readOption(node)
		}
		if l.check.IsUndefinedSymbol(symbol) {
			if l.nativeText {
				return l.fail(node, "native.dynamic_type", "undefined requires optional value storage")
			}
			return l.scalarOperation("Undefined") + "()"
		}
		if l.closureValues {
			if l.closureIdentityPlans[symbol] != nil && !identifierIsDirectCallee(node) {
				return l.closureIdentityName(symbol)
			}
			if binding := l.capturedBinding(symbol); binding != nil {
				value := l.closureRead(node, symbol, binding)
				if keepTag {
					return value
				}
				return l.closureProject(node, value)
			}
		}
		value := l.reference(node)
		if !keepTag && l.bindingTagged(symbol) {
			return l.scalarProjection(node, value)
		}
		return value
	case ast.KindDeleteExpression:
		target := node.Expression()
		if target.Kind == ast.KindElementAccessExpression && l.arrayMember(target) {
			receiver, key := l.arrayElementReference(target)
			return l.closuresOperation("ArrayDelete") + "(" + receiver + ", " + key + ")"
		}
		return l.unsupported(node, "delete")
	case ast.KindNullKeyword:
		if l.nativeText {
			return l.nativeNull(node)
		}
		return l.scalarOperation("Null") + "()"
	case ast.KindNumericLiteral:
		number, err := strconv.ParseFloat(node.Text(), 64)
		if err != nil || math.IsInf(number, 0) {
			return l.unsupported(node, "numeric_literal")
		}
		text := strconv.FormatFloat(number, 'f', -1, 64)
		if !strings.Contains(text, ".") {
			text += ".0"
		}
		return text
	case ast.KindBigIntLiteral:
		if l.globals == "" {
			return l.unsupported(node, "bigint_literal")
		}
		text := jsnum.ParsePseudoBigInt(node.Text())
		if _, err := strconv.ParseUint(text, 10, 64); err != nil {
			return l.fail(node, "native.integer_literal_range", "integer literal exceeds the largest native integer width")
		}
		return text
	case ast.KindStringLiteral, ast.KindNoSubstitutionTemplateLiteral:
		if l.nativeText {
			return quoteZiran(node.Text())
		}
		return l.stringLiteral(node)
	case ast.KindTrueKeyword:
		return "true"
	case ast.KindFalseKeyword:
		return "false"
	case ast.KindParenthesizedExpression, ast.KindSatisfiesExpression:
		return l.expressionWithTag(node.Expression(), keepTag)
	case ast.KindAsExpression, ast.KindTypeAssertionExpression:
		if node.Type().Kind == ast.KindNeverKeyword && l.synthetic(node.Type()) {
			return l.expression(node.Expression())
		}
		if !l.nativeText && ast.IsConstTypeReference(node.Type()) {
			return l.expressionWithTag(node.Expression(), keepTag)
		}
		return l.unsupported(node, "type_assertion")
	case ast.KindPropertyAccessExpression:
		if base := node.Expression(); node.Name().Text() == "size" && base.Kind == ast.KindCallExpression &&
			l.contractName(base.Expression()) == "typeInfo" && len(base.Arguments()) == 0 && len(base.TypeArguments()) == 1 {
			return "size_of(" + l.typeNode(base.TypeArguments()[0]) + ")"
		}
		if emitted, ok := l.lowerPreludeRead(node); ok {
			return emitted
		}
		if l.classMember(node) {
			value := l.classMemberReference(node).callee
			if keepTag {
				return value
			}
			return l.closureProject(node, value)
		}
		if access := l.stringAccess(node); access.receiver != nil {
			return l.lowerStringAccess(node, access, keepTag)
		}
		p := node.AsPropertyAccessExpression()
		if l.closureArrayElements(l.check.GetTypeAtLocation(p.Expression)) != nil {
			if p.Name().Text() != "length" || node.Flags&ast.NodeFlagsOptionalChain != 0 {
				return l.fail(node, "array.member", "this managed array property access is unsupported")
			}
			return l.arrayStage(node, "cast(float64)("+l.closuresOperation("ArrayLength")+"("+l.arrayReceiver(p.Expression)+"))")
		}
		if l.closureValues && l.closureObjectType(l.check.GetTypeAtLocation(p.Expression)) {
			value := l.closurePropertyRead(node)
			if keepTag {
				return value
			}
			return l.closureProject(node, value)
		}
		if member := l.managedMember(node); member.node != nil {
			return l.managedProperty(node, member, keepTag)
		}
		if node.Flags&ast.NodeFlagsOptionalChain != 0 {
			return l.unsupported(node, "optional_chain")
		}
		property := l.check.GetSymbolAtLocation(node.Name())
		if l.globals == "" && !authoredRecordField(property) && l.imports[l.check.GetSymbolAtLocation(p.Expression)] == "" {
			return l.unsupported(node, "property_access")
		}
		if authoredOptionalField(property) {
			if l.nativeText {
				return l.readOption(node)
			}
			if l.scalarSlot(property) {
				value := l.expression(p.Expression) + "." + l.name(node.Name()) + ".value"
				if keepTag {
					return value
				}
				return l.scalarProjection(node, value)
			}
			return l.fail(node, "optional.field", "use a typed nullish-coalescing expression to read an optional native record field")
		}
		value := l.expression(p.Expression) + "." + l.name(node.Name())
		if !keepTag && taggedScalar(l.declaredType(property)) {
			return l.scalarProjection(node, value)
		}
		if p.Name().Text() == "length" && l.nativeArrayType(l.check.GetTypeAtLocation(p.Expression)) {
			return "cast(float64)(" + l.expression(p.Expression) + ".count)"
		}
		return value
	case ast.KindElementAccessExpression:
		if l.arrayLengthAccess(node) {
			return l.arrayReadLength(node)
		}
		if access := l.stringAccess(node); access.receiver != nil {
			return l.lowerStringAccess(node, access, keepTag)
		}
		if l.closureValues && l.closureArrayElements(l.check.GetTypeAtLocation(node.AsElementAccessExpression().Expression)) != nil {
			value := l.closureElementRead(node)
			if keepTag {
				return value
			}
			if l.arrayMember(node) && scalarKinds(l.check.GetTypeAtLocation(node)) == scalarNumber {
				return l.scalarOperation("NumberProjection") + "(" + value + ")"
			}
			return l.closureProject(node, value)
		}
		if member := l.managedMember(node); member.node != nil {
			return l.managedProperty(node, member, keepTag)
		}
		if node.Flags&ast.NodeFlagsOptionalChain != 0 {
			return l.unsupported(node, "optional_chain")
		}
		e := node.AsElementAccessExpression()
		base := l.check.GetTypeAtLocation(e.Expression)
		if e.ArgumentExpression.Kind == ast.KindNumericLiteral && (base.IsTupleType() || l.nativeArrayType(base)) {
			index, err := strconv.ParseUint(e.ArgumentExpression.Text(), 10, 64)
			if err == nil {
				return l.expression(e.Expression) + "[" + strconv.FormatUint(index, 10) + "]"
			}
		}
		if l.globals == "" {
			return l.unsupported(node, "element_access")
		}
		return l.expression(e.Expression) + "[" + l.expression(e.ArgumentExpression) + "]"
	case ast.KindArrayLiteralExpression:
		if l.closureArrayElements(l.check.GetContextualType(node, 0)) != nil || l.closureArrayElements(l.check.GetTypeAtLocation(node)) != nil {
			return l.closureArrayLiteral(node)
		}
		typ := l.check.GetContextualType(node, 0)
		if !l.nativeText && (typ == nil || !typ.IsTupleType()) {
			return l.arrayLowering(node)
		}
		var values []string
		for _, element := range node.Elements() {
			values = append(values, l.expression(element))
		}
		prefix := ""
		if node == l.declaredArray && l.nativeArrayType(typ) {
			prefix = ""
		} else if element := l.nativeArrayLiteralElement(node, typ); element != nil {
			prefix = l.typeNode(element)
		} else if l.synthetic(node) {
			if typ != nil && typ.IsTupleType() {
				args := l.check.GetTypeArguments(typ)
				if len(args) > 0 {
					prefix = l.resolvedType(node, args[0])
				}
			} else if typ != nil && l.check.GetElementTypeOfArrayType(typ) != nil {
				prefix = l.resolvedType(node, l.check.GetElementTypeOfArrayType(typ))
			}
		}
		return prefix + ".[" + strings.Join(values, ", ") + "]"
	case ast.KindPrefixUnaryExpression:
		unary := node.AsPrefixUnaryExpression()
		switch unary.Operator {
		case ast.KindMinusToken:
			flags := l.numericOperandFlags(unary.Operand)
			if flags&checker.TypeFlagsNumberLike != 0 || l.globals != "" && flags&checker.TypeFlagsBigIntLike != 0 {
				return "(-" + l.expression(unary.Operand) + ")"
			}
		case ast.KindExclamationToken:
			return "(!" + l.condition(unary.Operand) + ")"
		case ast.KindTildeToken:
			if l.globals != "" {
				return "(~" + l.expression(unary.Operand) + ")"
			}
		}
		return l.unsupported(node, "unary")
	case ast.KindBinaryExpression:
		return l.binary(node, keepTag)
	case ast.KindConditionalExpression:
		ternary := node.AsConditionalExpression()
		if l.closureValues && l.closureExpressionNeedsStatements(node) {
			return l.closureConditional(node, keepTag)
		}
		condition := l.condition(ternary.Condition)
		if l.scalarNeedsTag(node) {
			value := "(ifx " + condition + " then " + l.scalarValue(ternary.WhenTrue) + " else " + l.scalarValue(ternary.WhenFalse) + ")"
			if keepTag {
				return value
			}
			return l.scalarProjection(node, value)
		}
		return "(ifx " + condition + " then " + l.expression(ternary.WhenTrue) + " else " + l.expression(ternary.WhenFalse) + ")"
	case ast.KindTypeOfExpression:
		operation := "TypeOf"
		if l.nativeText {
			operation = "TypeOfNative"
		}
		return l.scalarOperation(operation) + "(" + l.scalarValue(node.Expression()) + ")"
	case ast.KindCallExpression:
		if l.isSelectedOptionalCall(node) {
			return l.lowerSelectedOptionalCall(node, node, nil, keepTag)
		}
		return l.call(node, keepTag)
	case ast.KindArrowFunction, ast.KindFunctionExpression:
		if l.closureValues {
			return l.closureValueExpression(node)
		}
		return l.procedureLiteral(node)
	case ast.KindObjectLiteralExpression:
		if l.closureObjectType(l.check.GetTypeAtLocation(node)) {
			return l.closureObjectLiteral(node)
		}
		if l.managedValueType(l.check.GetTypeAtLocation(node)) {
			return l.managedRecord(node)
		}
		if l.globals == "" {
			typ := l.check.GetContextualType(node, 0)
			if typ == nil {
				return l.unsupported(node, "object_identity")
			}
			fields := l.check.GetPropertiesOfType(typ)
			if len(fields) == 0 {
				return l.unsupported(node, "object_identity")
			}
			for _, field := range fields {
				if !authoredRecordField(field) {
					return l.unsupported(node, "object_identity")
				}
			}
		}
		return l.recordValue(node)
	default:
		return l.unsupported(node, "expression")
	}
}

func quoteZiran(value string) string {
	var out strings.Builder
	out.WriteByte('"')
	for _, b := range []byte(value) {
		switch b {
		case 0:
			out.WriteString("\\0")
		case '\\', '"':
			out.WriteByte('\\')
			out.WriteByte(b)
		case '\n':
			out.WriteString("\\n")
		case '\r':
			out.WriteString("\\r")
		case '\t':
			out.WriteString("\\t")
		default:
			out.WriteByte(b)
		}
	}
	out.WriteByte('"')
	return out.String()
}

func (l *lowerer) numericOperandFlags(node *ast.Node) checker.TypeFlags {
	typ := l.check.GetTypeAtLocation(node)
	flags := typ.Flags()
	if typ.IsUnion() {
		if l.check.IsTypeAssignableTo(typ, l.check.GetNumberType()) {
			flags |= checker.TypeFlagsNumberLike
		} else if l.check.IsTypeAssignableTo(typ, l.check.GetBigIntType()) {
			flags |= checker.TypeFlagsBigIntLike
		}
	}
	return flags
}

func (l *lowerer) binary(node *ast.Node, keepTag bool) string {
	binary := node.AsBinaryExpression()
	kind := binary.OperatorToken.Kind
	operator := scanner.TokenToString(kind)
	leftType := l.check.GetTypeAtLocation(binary.Left)
	rightType := l.check.GetTypeAtLocation(binary.Right)
	left, right := l.numericOperandFlags(binary.Left), l.numericOperandFlags(binary.Right)
	integers := l.globals != "" && left&checker.TypeFlagsBigIntLike != 0 && right&checker.TypeFlagsBigIntLike != 0
	if l.roundTrip && (left|right)&checker.TypeFlagsBigIntLike != 0 {
		integers = false
		switch kind {
		case ast.KindEqualsEqualsEqualsToken, ast.KindExclamationEqualsEqualsToken,
			ast.KindLessThanToken, ast.KindLessThanEqualsToken, ast.KindGreaterThanToken, ast.KindGreaterThanEqualsToken:
			width := l.roundTripIntegerType(binary.Left)
			integers = width != "" && width == l.roundTripIntegerType(binary.Right)
		}
		if !integers {
			return l.fail(node, "roundtrip.integer_expression", "expected a wrapped integer operation or comparison of equal native integer types")
		}
	}
	switch kind {
	case ast.KindCommaToken:
		if scalarKinds(rightType) != 0 {
			return l.scalarSequence(node, binary.Left, binary.Right, keepTag)
		}
		return l.unsupported(node, "comma_expression")
	case ast.KindQuestionQuestionToken:
		return l.coalesce(node, binary.Left, binary.Right, keepTag)
	case ast.KindInKeyword:
		if l.closureArrayElements(rightType) != nil {
			return l.arrayPropertyPresence(binary.Left, binary.Right)
		}
		if binary.Left.Kind == ast.KindPrivateIdentifier {
			return l.classPrivatePresence(node, binary.Left, binary.Right)
		}
		if l.classValueType(l.check.GetTypeAtLocation(binary.Right)) {
			value := l.classPropertyPresence(node, binary.Left, binary.Right)
			if keepTag {
				return l.scalarOperation("Boolean") + "(" + value + ")"
			}
			return value
		}
		return l.propertyPresence(node, binary.Left, binary.Right)
	case ast.KindInstanceOfKeyword:
		return l.instanceOf(node, binary.Left, binary.Right)
	case ast.KindEqualsEqualsToken, ast.KindExclamationEqualsToken:
		return l.fail(node, "lower.coercive_equality", "coercive equality is unsupported")
	case ast.KindEqualsEqualsEqualsToken, ast.KindExclamationEqualsEqualsToken:
		if l.classValueType(leftType) || l.classValueType(rightType) {
			return l.classIdentityComparison(binary.Left, binary.Right, kind == ast.KindExclamationEqualsEqualsToken)
		}
		if l.nativeText {
			if text, matched := l.undefinedComparison(node, binary); matched {
				return text
			}
		}
		var equal string
		if l.scalarNeedsTag(binary.Left) || l.scalarNeedsTag(binary.Right) {
			equal = l.scalarOperation("ScalarEqual") + "(" + l.scalarValue(binary.Left) + ", " + l.scalarValue(binary.Right) + ")"
		} else if !l.nativeText && scalarKinds(leftType) == scalarString && scalarKinds(rightType) == scalarString {
			equal = l.scalarOperation("StringEqual") + "(" + l.expression(binary.Left) + ", " + l.expression(binary.Right) + ")"
		}
		if equal != "" {
			if kind == ast.KindExclamationEqualsEqualsToken {
				return "(!" + equal + ")"
			}
			return equal
		}
		if l.globals == "" && !(l.roundTrip && integers) && (scalarKinds(leftType) == 0 || scalarKinds(rightType) == 0) {
			return l.unsupported(node, "strict_equality")
		}
		operator = operator[:2]
	case ast.KindAmpersandAmpersandToken, ast.KindBarBarToken:
		if l.classNeedsStatements(binary.Left) || l.classNeedsStatements(binary.Right) ||
			(scalarKinds(leftType) == scalarBoolean && scalarKinds(rightType) == scalarBoolean &&
				(l.arrayNeedsStatements(node) || l.closureValues && l.closureExpressionNeedsStatements(node))) {
			if scalarKinds(leftType) != scalarBoolean || scalarKinds(rightType) != scalarBoolean {
				return l.fail(node, "class.logical_value", "short-circuit class expressions require boolean operands")
			}
			value := l.classBooleanChain(node, binary.Left, binary.Right, kind == ast.KindAmpersandAmpersandToken)
			if keepTag {
				return l.scalarOperation("Boolean") + "(" + value + ")"
			}
			return value
		}
		if l.scalarLogicalOperands(binary.Left, binary.Right) && l.checkedValueType(l.check.GetTypeAtLocation(node)) {
			operation := "And"
			if kind == ast.KindBarBarToken {
				operation = "Or"
			}
			return l.scalarShortCircuit(node, binary.Left, binary.Right, operation, keepTag)
		}
		return "(" + l.condition(binary.Left) + " " + operator + " " + l.condition(binary.Right) + ")"
	case ast.KindAmpersandToken, ast.KindBarToken, ast.KindCaretToken,
		ast.KindLessThanLessThanToken, ast.KindGreaterThanGreaterThanToken:
		if l.globals == "" {
			return l.unsupported(node, "bitwise")
		}
	case ast.KindPercentToken:
		if !integers {
			return l.unsupported(node, "binary_operator")
		}
	case ast.KindPlusToken:
		if !l.nativeText && scalarKinds(leftType) == scalarString && scalarKinds(rightType) == scalarString {
			leftValue := l.arrayReceiver(binary.Left)
			rightValue := l.arrayReceiver(binary.Right)
			value := l.closureFrameValue(node, l.closuresOperation("StringConcat")+"(__ts_execution, "+leftValue+", "+rightValue+")")
			if keepTag {
				return value
			}
			return l.scalarProjection(node, value)
		}
		fallthrough
	case ast.KindMinusToken, ast.KindAsteriskToken, ast.KindSlashToken,
		ast.KindLessThanToken, ast.KindLessThanEqualsToken, ast.KindGreaterThanToken, ast.KindGreaterThanEqualsToken:
		if !integers && (scalarKinds(leftType) != scalarNumber || scalarKinds(rightType) != scalarNumber) {
			if l.globals != "" && (left|right)&checker.TypeFlagsBigIntLike != 0 {
				return l.fail(node, "native.mixed_numeric", "use an explicit conversion between native integers and TypeScript number")
			}
			return l.unsupported(node, "binary_operands")
		}
	default:
		return l.unsupported(node, "binary_operator")
	}
	return "(" + l.expression(binary.Left) + " " + operator + " " + l.expression(binary.Right) + ")"
}

func (l *lowerer) call(node *ast.Node, keepTag bool) string {
	call := node.AsCallExpression()
	if l.roundTrip {
		if text, recognized := l.roundTripIntegerCall(node, call); recognized {
			return text
		}
	}
	if method := l.arrayStaticMethod(node); method != "" {
		return l.arrayStaticCall(node, method)
	}
	if !l.nativeText && managedArrayType(l.check, l.check.GetTypeAtLocation(node)) && l.standardValue(call.Expression, "Array") {
		return l.constructArray(node)
	}
	if l.arrayMember(call.Expression) && call.Expression.Kind == ast.KindPropertyAccessExpression {
		return l.arrayBuiltinCall(node, keepTag)
	}
	if text, ok := l.stringBuiltinCall(node, keepTag); ok {
		return text
	}
	if text, ok := l.preludeNativeTextCall(node); ok {
		return text
	}
	if call.Expression.Kind == ast.KindSuperKeyword {
		return l.classSuperCall(node)
	}
	if node.Flags&ast.NodeFlagsOptionalChain != 0 && !l.knownOptionalCall(node) {
		return l.unsupported(node, "optional_chain")
	}
	signature := l.check.GetResolvedSignature(node)
	if signature == nil {
		return l.unsupported(node, "call")
	}
	if name := l.contractName(call.Expression); name != "" {
		return l.lowerContractCall(node, name)
	}
	castType := ""
	if l.isNative(call.Expression) && nativeScalar(call.Expression.Text()) {
		castType = call.Expression.Text()
	} else if call.Expression.Kind == ast.KindIdentifier && call.Expression.Text() == "Number" && (l.synthetic(call.Expression) || preludeBundled(l.check, l.check.GetSymbolAtLocation(call.Expression))) {
		castType = "float64"
	}
	if castType != "" {
		if call.TypeArguments != nil {
			return l.unsupported(node, "call_type_arguments")
		}
		if len(call.Arguments.Nodes) != 1 {
			return l.fail(node, "native.cast_arity", "native scalar cast requires one argument")
		}
		return "cast(" + castType + ")(" + l.expression(call.Arguments.Nodes[0]) + ")"
	}
	if decl := l.sharedClosureProcedure(node); decl != nil {
		return l.sharedClosureCall(node, decl, keepTag)
	}
	if l.numericArrays && l.closureImportedCallee(call.Expression) && l.arraySignature(signature) {
		return l.fail(node, "array.cross_module", "passing managed arrays across modules requires shared TypeScript execution state")
	}
	if l.closureValues && !l.closureImportedCallee(call.Expression) {
		if declaredNode := l.closureDeclaredCallee(call.Expression); declaredNode != nil {
			return l.closureDirectCall(node, l.closurePlans[declaredNode], keepTag)
		}
		if l.functionValueType(l.check.GetTypeAtLocation(call.Expression)) || l.closureCalleeIsClosure(call.Expression) {
			return l.closureCall(node, l.closureDispatchReference(call.Expression), keepTag)
		}
	}
	if emitted, ok := l.lowerPreludeCall(node); ok {
		return emitted
	}
	if l.isNative(call.Expression) && call.Expression.Text() == "nativeInit" {
		if call.TypeArguments == nil || len(call.TypeArguments.Nodes) != 1 {
			return l.fail(node, "native.init_type", "nativeInit requires an explicit native value type")
		}
		if len(call.Arguments.Nodes) == 1 && l.inputParameter(call.Arguments.Nodes[0], call.TypeArguments.Nodes[0]) {
			return l.expression(call.Arguments.Nodes[0])
		}
		if len(call.Arguments.Nodes) == 1 && call.Arguments.Nodes[0].Kind == ast.KindArrayLiteralExpression &&
			l.nativeArrayType(l.check.GetTypeAtLocation(call.TypeArguments.Nodes[0])) {
			return l.expression(call.Arguments.Nodes[0])
		}
		if len(call.Arguments.Nodes) != 1 || call.Arguments.Nodes[0].Kind != ast.KindObjectLiteralExpression {
			return l.fail(node, "native.init_record", "nativeInit requires a record or fixed-array initializer, or its NativeInput parameter")
		}
		if l.synthetic(call.Expression) {
			return l.recordValue(call.Arguments.Nodes[0])
		}
		return l.typeNode(call.TypeArguments.Nodes[0]) + l.recordValue(call.Arguments.Nodes[0])
	}
	if l.isNative(call.Expression) && call.Expression.Text() == "nativePtrDeref" {
		if len(node.Arguments()) != 1 || l.check.GetReturnTypeOfSignature(signature).Flags()&checker.TypeFlagsVoid != 0 {
			return l.fail(node, "native.pointer_deref", "dereference requires a non-null pointer to concrete native storage")
		}
		return "(<<" + l.expression(node.Arguments()[0]) + ")"
	}
	if call.TypeArguments != nil && !(l.isNative(call.Expression) && call.Expression.Text() == "nativeRef" && len(call.TypeArguments.Nodes) == 1) {
		return l.unsupported(node, "call_type_arguments")
	}
	if l.isNative(call.Expression) && call.Expression.Text() == "nativeCallerLocation" {
		if node.Parent.Kind != ast.KindParameter || node.Parent.Initializer() != node {
			return l.fail(node, "native.caller_location", "nativeCallerLocation() is only supported as a named parameter default")
		}
		return "#caller_location"
	}
	args := l.callArguments(node, signature, false)
	decl := signature.Declaration()
	if !l.closureValues && l.exceptions.bridges[decl] {
		if !l.closureImportedCallee(call.Expression) {
			return l.fail(node, "closure.cross_module_callee", "cross-module closure calls require a direct imported binding")
		}
		target := l.closureBridgeCallee(decl, l.expression(unwrapParens(call.Expression)))
		invocation, _ := l.throwingCall(node, target, args)
		return invocation
	}
	if l.managed != nil && decl != nil && decl.Kind == ast.KindFunctionDeclaration &&
		!ast.GetSourceFileOfNode(decl).IsDeclarationFile {
		return l.managedCall(node, call.Expression, decl, args)
	}
	if !l.nativeText && call.Expression.Kind == ast.KindIdentifier && (l.closureValues || l.managed != nil || l.plainContext) {
		switch call.Expression.Text() {
		case "BuilderFinish", "TextView":
			context := "__ts_execution"
			makeString := "__ts_closures.MakeString"
			if l.closureValues {
				makeString = l.closuresOperation("MakeString")
			} else if l.managed == nil {
				context = "EnsureRealm()"
			}
			return l.scalarOperation("StringRef") + "(" + makeString + "(" + context + ", " + call.Expression.Text() + "(" + strings.Join(args, ", ") + ")))"
		}
	}
	if l.isNative(call.Expression) {
		switch call.Expression.Text() {
		case "nativePrint":
			return "print(" + strings.Join(args, ", ") + ")"
		case "nativePtrSet":
			return l.fail(node, "native.pointer_set", "nativePtrSet requires a standalone write statement")
		case "nativeRef", "nativeDeref":
			if len(args) != 1 {
				return l.fail(node, "native.reference_arity", "nativeRef and nativeDeref require exactly one value")
			}
			op := "*"
			if call.Expression.Text() == "nativeDeref" {
				op = "<<"
			}
			return "(" + op + args[0] + ")"
		case "nativeAt":
			if len(args) != 2 {
				return l.fail(node, "native.index_arity", "nativeAt requires a collection and one native integer index")
			}
			return args[0] + "[" + args[1] + "]"
		case "nativeSlice":
			if len(args) < 1 || len(args) > 3 {
				return l.fail(node, "native.slice_arity", "nativeSlice requires backing storage and up to two native integer bounds")
			}
			bounds := [2]string{}
			copy(bounds[:], args[1:])
			return args[0] + "[" + bounds[0] + ":" + bounds[1] + "]"
		case "nativeSet":
			return l.fail(node, "native.set_expression", "nativeSet requires statement context")
		}
	}
	callee := l.expression(call.Expression)
	if text, ok := l.throwingCall(node, callee, args); ok {
		return text
	}
	return callee + "(" + strings.Join(args, ", ") + ")"
}

func (l *lowerer) callArguments(node *ast.Node, signature *checker.Signature, selected bool) []string {
	arguments := node.Arguments()
	args := make([]string, 0, len(arguments))
	parameters := signature.Parameters()
	decl := signature.Declaration()
	authored := decl != nil && !ast.GetSourceFileOfNode(decl).IsDeclarationFile
	for i, arg := range arguments {
		if l.nativeText && i < len(parameters) && authoredOptionalParameter(parameters[i]) {
			args = append(args, l.optionValue(arg))
			continue
		}
		var expected *checker.Type
		if authored {
			expected = l.check.GetContextualType(arg, 0)
			if i < len(parameters) && (selected || authoredOptionalParameter(parameters[i])) {
				expected = l.declaredType(parameters[i])
			}
		}
		args = append(args, l.valueFor(arg, expected))
	}
	if authored && decl.Kind == ast.KindFunctionDeclaration {
		for _, parameter := range decl.Parameters()[min(len(args), len(decl.Parameters())):] {
			if parameter.AsParameterDeclaration().QuestionToken != nil {
				args = append(args, l.name(parameter.Name())+" = "+l.missingOptionalArgument())
				continue
			}
			value := parameter.Initializer()
			if l.globals == "" || value == nil || value.Kind != ast.KindCallExpression || !l.isNative(value.Expression()) || value.Expression().Text() != "nativeCallerLocation" {
				continue
			}
			span := l.span(node)
			args = append(args, fmt.Sprintf("%s = .{fully_pathed_filename = %s, line_number = %d, column_number = %d}", l.name(parameter.Name()), quoteZiran(sourceLocationPath(l.program, span.Path)), span.Line, span.Column))
		}
	} else if authored {
		for _, parameter := range parameters[min(len(args), len(parameters)):] {
			if !authoredOptionalParameter(parameter) {
				break
			}
			args = append(args, l.missingOptionalArgument())
		}
	}
	return args
}

func (l *lowerer) recordValue(node *ast.Node) string {
	var fields []string
	optional := make(map[string]*ast.Symbol)
	var optionalOrder []string
	typ := l.check.GetContextualType(node, 0)
	if typ != nil {
		for _, property := range l.check.GetPropertiesOfType(typ) {
			if authoredOptionalField(property) {
				optional[property.Name()] = property
				optionalOrder = append(optionalOrder, property.Name())
			}
		}
	}
	zeroed := typ != nil && l.zeroInitializedRecord(typ)
	for _, field := range node.AsObjectLiteralExpression().Properties.Nodes {
		if field.Kind != ast.KindPropertyAssignment {
			return l.unsupported(field, "record_initializer")
		}
		name := l.name(field.Name())
		initializer := field.Initializer()
		if zeroed && l.nativeZeroCall(initializer) && optional[name] == nil {
			continue
		}
		var value string
		if property := optional[name]; property != nil {
			if l.nativeText {
				value = l.optionValue(initializer)
			} else if l.scalarSlot(property) {
				value = l.scalarOperation("Present") + "(" + l.scalarValue(initializer) + ")"
			} else {
				value = ".{has_value = true, value = " + l.expression(initializer) + "}"
			}
			delete(optional, name)
		} else {
			var expected *checker.Type
			if typ != nil {
				property := l.check.GetPropertyOfType(typ, field.Name().Text())
				if authoredRecordField(property) {
					expected = l.declaredType(property)
				}
			}
			value = l.valueFor(initializer, expected)
		}
		fields = append(fields, name+" = "+value)
	}
	for _, name := range optionalOrder {
		if optional[name] != nil {
			fields = append(fields, name+" = .{}")
		}
	}
	return ".{" + strings.Join(fields, ", ") + "}"
}

func authoredOptionalField(symbol *ast.Symbol) bool {
	if symbol == nil || symbol.Flags()&ast.SymbolFlagsOptional == 0 || !authoredRecordField(symbol) {
		return false
	}
	for _, declaration := range symbol.Declarations() {
		if declaration.Kind == ast.KindPropertySignature && ast.HasQuestionToken(declaration) {
			return true
		}
	}
	return false
}

func authoredRecordField(symbol *ast.Symbol) bool {
	if symbol == nil {
		return false
	}
	for _, declaration := range symbol.Declarations() {
		if declaration.Kind == ast.KindPropertySignature && !ast.GetSourceFileOfNode(declaration).IsDeclarationFile {
			return true
		}
	}
	return false
}

func (l *lowerer) coalesce(node, left, right *ast.Node, keepTag bool) string {
	if l.nativeText {
		return l.optionCoalesce(node, left, right)
	}
	leftType := l.check.GetTypeAtLocation(left)
	if l.scalarNeedsTag(left) && l.checkedValueType(l.check.GetTypeAtLocation(node)) {
		return l.scalarShortCircuit(node, left, right, "Coalesce", keepTag)
	}
	if kinds := scalarKinds(leftType); kinds != 0 && kinds&(scalarNull|scalarUndefined) == 0 {
		return l.expression(left)
	}
	return l.fail(node, "optional.coalesce", "nullish coalescing requires operands with a checked value representation")
}

func stableRecordPlace(node *ast.Node) bool {
	for node.Kind == ast.KindParenthesizedExpression || node.Kind == ast.KindPropertyAccessExpression {
		if node.Flags&ast.NodeFlagsOptionalChain != 0 {
			return false
		}
		node = node.Expression()
	}
	return node.Kind == ast.KindIdentifier
}

func (l *lowerer) inputParameter(value *ast.Node, record *ast.Node) bool {
	if value.Kind != ast.KindIdentifier {
		return false
	}
	decl := l.declarationForName(value)
	if decl == nil || decl.Kind != ast.KindParameter || decl.Type() == nil || decl.Type().Kind != ast.KindTypeReference {
		return false
	}
	reference := decl.Type().AsTypeReferenceNode()
	args := decl.Type().TypeArguments()
	return l.isNative(reference.TypeName) && reference.TypeName.Text() == "NativeInput" && len(args) == 1 &&
		l.check.GetTypeAtLocation(args[0]) == l.check.GetTypeAtLocation(record)
}

func (l *lowerer) declaredOperandType(operand *ast.Node) *checker.Type {
	operand = ast.SkipParentheses(operand)
	name := operand
	if operand.Kind == ast.KindPropertyAccessExpression {
		name = operand.Name()
	}
	if name.Kind == ast.KindIdentifier {
		if symbol := l.check.GetSymbolAtLocation(name); symbol != nil {
			if symbol.Flags()&ast.SymbolFlagsAlias != 0 {
				symbol = l.check.GetAliasedSymbol(symbol)
			}
			return l.check.GetTypeOfSymbol(symbol)
		}
	}
	return l.check.GetTypeAtLocation(operand)
}

func (l *lowerer) zeroInitializedRecord(typ *checker.Type) bool {
	for _, property := range l.check.GetPropertiesOfType(l.check.RemoveMissingOrUndefinedType(typ)) {
		if l.nativeStorageBrand(property) == "nativeInitialization" {
			return true
		}
	}
	return false
}
