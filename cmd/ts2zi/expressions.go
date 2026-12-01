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
	if l.err != nil {
		return ""
	}
	switch node.Kind {
	case ast.KindIdentifier:
		switch l.contractName(node) {
		case "nativeDefined", "nativeTarget", "nativeOS":
			return l.fail(node, "contract.condition", "use the compile-time contract in an if condition")
		}
		if l.isUndefined(node) {
			return l.fail(node, "native.dynamic_type", "undefined requires optional value storage")
		}
		if l.optionalPlace(node) != nil {
			return l.readOption(node)
		}
		return l.reference(node)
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
		return quoteZiran(node.Text())
	case ast.KindTrueKeyword:
		return "true"
	case ast.KindFalseKeyword:
		return "false"
	case ast.KindNullKeyword:
		return l.nativeNull(node)
	case ast.KindParenthesizedExpression:
		return l.expression(node.Expression())
	case ast.KindAsExpression:
		if node.Type().Kind == ast.KindNeverKeyword && l.synthetic(node.Type()) {
			return l.expression(node.Expression())
		}
		return l.unsupported(node, "type_assertion")
	case ast.KindPropertyAccessExpression:
		p := node.AsPropertyAccessExpression()
		if p.QuestionDotToken != nil {
			return l.unsupported(node, "property_access")
		}
		property := l.check.GetSymbolAtLocation(node.Name())
		if l.globals == "" && !authoredRecordField(property) && l.imports[l.check.GetSymbolAtLocation(p.Expression)] == "" {
			return l.unsupported(node, "property_access")
		}
		if authoredOptionalField(property) {
			return l.readOption(node)
		}
		if p.Name().Text() == "length" && l.nativeArrayType(l.check.GetTypeAtLocation(p.Expression)) {
			return "cast(float64)(" + l.expression(p.Expression) + ".count)"
		}
		return l.expression(p.Expression) + "." + l.name(node.Name())
	case ast.KindElementAccessExpression:
		if node.Flags&ast.NodeFlagsOptionalChain != 0 {
			return l.unsupported(node, "element_access")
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
		typ := l.check.GetContextualType(node, 0)
		if l.globals == "" {
			if typ == nil || !typ.IsTupleType() {
				return l.unsupported(node, "array_identity")
			}
		}
		var values []string
		for _, element := range node.Elements() {
			values = append(values, l.expression(element))
		}
		prefix := ""
		if element := l.nativeArrayLiteralElement(node, typ); element != nil {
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
		return l.binary(node)
	case ast.KindConditionalExpression:
		ternary := node.AsConditionalExpression()
		return "(ifx " + l.condition(ternary.Condition) + " then " + l.expression(ternary.WhenTrue) + " else " + l.expression(ternary.WhenFalse) + ")"
	case ast.KindCallExpression:
		return l.call(node)
	case ast.KindArrowFunction:
		return l.procedureLiteral(node)
	case ast.KindObjectLiteralExpression:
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

func (l *lowerer) binary(node *ast.Node) string {
	binary := node.AsBinaryExpression()
	kind := binary.OperatorToken.Kind
	operator := scanner.TokenToString(kind)
	left := l.numericOperandFlags(binary.Left)
	right := l.numericOperandFlags(binary.Right)
	integers := l.globals != "" && left&checker.TypeFlagsBigIntLike != 0 && right&checker.TypeFlagsBigIntLike != 0
	switch kind {
	case ast.KindQuestionQuestionToken:
		return l.coalesce(node, binary.Left, binary.Right)
	case ast.KindEqualsEqualsToken, ast.KindExclamationEqualsToken:
		return l.fail(node, "lower.coercive_equality", "coercive equality is unsupported")
	case ast.KindEqualsEqualsEqualsToken, ast.KindExclamationEqualsEqualsToken:
		if text, matched := l.undefinedComparison(node, binary); matched {
			return text
		}
		const comparable = checker.TypeFlagsNumberLike | checker.TypeFlagsBooleanLike | checker.TypeFlagsStringLike
		if l.globals == "" && (left&comparable == 0 || right&comparable == 0) {
			return l.unsupported(node, "strict_equality")
		}
		operator = operator[:2]
	case ast.KindAmpersandAmpersandToken, ast.KindBarBarToken:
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
	case ast.KindPlusToken, ast.KindMinusToken, ast.KindAsteriskToken, ast.KindSlashToken,
		ast.KindLessThanToken, ast.KindLessThanEqualsToken, ast.KindGreaterThanToken, ast.KindGreaterThanEqualsToken:
		if !integers && (left&checker.TypeFlagsNumberLike == 0 || right&checker.TypeFlagsNumberLike == 0) {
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

func (l *lowerer) call(node *ast.Node) string {
	call := node.AsCallExpression()
	signature := l.check.GetResolvedSignature(node)
	if call.QuestionDotToken != nil || signature == nil {
		return l.unsupported(node, "call")
	}
	if name := l.contractName(call.Expression); name != "" {
		return l.lowerContractCall(node, name)
	}
	if l.isNative(call.Expression) && call.Expression.Text() == "nativeInit" {
		if call.TypeArguments == nil || len(call.TypeArguments.Nodes) != 1 {
			return l.fail(node, "native.init_type", "nativeInit requires an explicit native record type")
		}
		if len(call.Arguments.Nodes) != 1 || call.Arguments.Nodes[0].Kind != ast.KindObjectLiteralExpression {
			return l.fail(node, "native.init_record", "nativeInit requires one record initializer")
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
	if call.TypeArguments != nil {
		return l.unsupported(node, "call_type_arguments")
	}
	castType := ""
	if l.isNative(call.Expression) && nativeScalar(call.Expression.Text()) {
		castType = call.Expression.Text()
	} else if call.Expression.Kind == ast.KindIdentifier && call.Expression.Text() == "Number" && l.synthetic(call.Expression) {
		castType = "float64"
	}
	if castType != "" {
		if len(call.Arguments.Nodes) != 1 {
			return l.fail(node, "native.cast_arity", "native scalar cast requires one argument")
		}
		return "cast(" + castType + ")(" + l.expression(call.Arguments.Nodes[0]) + ")"
	}
	if l.isNative(call.Expression) && call.Expression.Text() == "nativeCallerLocation" {
		if node.Parent.Kind != ast.KindParameter || node.Parent.Initializer() != node {
			return l.fail(node, "native.caller_location", "nativeCallerLocation() is only supported as a named parameter default")
		}
		return "#caller_location"
	}
	args := make([]string, 0, len(call.Arguments.Nodes))
	parameters := signature.Parameters()
	for index, arg := range call.Arguments.Nodes {
		if index < len(parameters) && authoredOptionalParameter(parameters[index]) {
			args = append(args, l.optionValue(arg))
		} else {
			args = append(args, l.expression(arg))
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
	for _, parameter := range parameters[min(len(args), len(parameters)):] {
		if !authoredOptionalParameter(parameter) {
			break
		}
		args = append(args, ".{}")
	}
	if decl := signature.Declaration(); l.globals != "" && decl != nil && decl.Kind == ast.KindFunctionDeclaration {
		for _, parameter := range decl.Parameters()[min(len(args), len(decl.Parameters())):] {
			value := parameter.Initializer()
			if value == nil || value.Kind != ast.KindCallExpression || !l.isNative(value.Expression()) || value.Expression().Text() != "nativeCallerLocation" {
				continue
			}
			span := l.span(node)
			args = append(args, fmt.Sprintf("%s = .{fully_pathed_filename = %s, line_number = %d, column_number = %d}", l.name(parameter.Name()), quoteZiran(span.Path), span.Line, span.Column))
		}
	}
	return l.expression(call.Expression) + "(" + strings.Join(args, ", ") + ")"
}

func (l *lowerer) recordValue(node *ast.Node) string {
	var fields []string
	optional := make(map[string]bool)
	var optionalOrder []string
	if typ := l.check.GetContextualType(node, 0); typ != nil {
		for _, property := range l.check.GetPropertiesOfType(typ) {
			if authoredOptionalField(property) {
				optional[property.Name()] = true
				optionalOrder = append(optionalOrder, property.Name())
			}
		}
	}
	for _, field := range node.AsObjectLiteralExpression().Properties.Nodes {
		if field.Kind != ast.KindPropertyAssignment {
			return l.unsupported(field, "record_initializer")
		}
		name := l.name(field.Name())
		var value string
		if optional[name] {
			value = l.optionValue(field.Initializer())
			delete(optional, name)
		} else {
			value = l.expression(field.Initializer())
		}
		fields = append(fields, name+" = "+value)
	}
	for _, name := range optionalOrder {
		if optional[name] {
			fields = append(fields, name+" = .{}")
		}
	}
	return ".{" + strings.Join(fields, ", ") + "}"
}

func authoredOptionalField(symbol *ast.Symbol) bool {
	return symbol != nil && symbol.Flags()&ast.SymbolFlagsOptional != 0 && authoredRecordField(symbol)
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

func (l *lowerer) coalesce(node, left, right *ast.Node) string {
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

func stableRecordPlace(node *ast.Node) bool {
	for node.Kind == ast.KindParenthesizedExpression || node.Kind == ast.KindPropertyAccessExpression {
		if node.Flags&ast.NodeFlagsOptionalChain != 0 {
			return false
		}
		node = node.Expression()
	}
	return node.Kind == ast.KindIdentifier
}
