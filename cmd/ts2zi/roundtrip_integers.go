package main

import (
	"strconv"

	"github.com/microsoft/TypeScript/tsc/internal/ast"
	"github.com/microsoft/TypeScript/tsc/internal/jsnum"
	"github.com/microsoft/TypeScript/tsc/internal/scanner"
)

func roundTripIntegerAlias(node *ast.Node) bool {
	if node == nil || node.Kind != ast.KindTypeAliasDeclaration || len(node.TypeParameters()) != 0 || node.Type().Kind != ast.KindBigIntKeyword {
		return false
	}
	switch node.Name().Text() {
	case "s8", "s16", "s32", "s64", "u8", "u16", "u32", "u64":
		return true
	}
	return false
}

func (l *lowerer) roundTripIntegerCall(node *ast.Node, call *ast.CallExpression) (string, bool) {
	if l.exceptions.nativeDivisions[node] {
		return l.fail(node, "lower.exceptions.call_position", "a division that may throw requires a statement-level evaluation point"), true
	}
	callee := unwrapParens(call.Expression)
	if callee.Kind != ast.KindPropertyAccessExpression || !l.standardValue(callee.Expression(), "BigInt") {
		return "", false
	}
	method := callee.Name().Text()
	if method != "asIntN" && method != "asUintN" {
		return "", false
	}
	args := call.Arguments.Nodes
	if len(args) != 2 || args[0].Kind != ast.KindNumericLiteral || node.Flags&ast.NodeFlagsOptionalChain != 0 {
		return l.fail(node, "roundtrip.integer_width", "expected a fixed integer width and a value"), true
	}
	bits, _ := strconv.Atoi(args[0].Text())
	if bits != 8 && bits != 16 && bits != 32 && bits != 64 {
		return l.fail(args[0], "roundtrip.integer_width", "expected integer width 8, 16, 32, or 64"), true
	}
	name := "u" + strconv.Itoa(bits)
	if method == "asIntN" {
		name = "s" + strconv.Itoa(bits)
	}
	value := unwrapParens(args[1])
	if value.Kind == ast.KindBigIntLiteral {
		raw, err := strconv.ParseUint(jsnum.ParsePseudoBigInt(value.Text()), 10, 64)
		if err != nil {
			return l.fail(value, "roundtrip.integer_literal", "expected a native integer bit pattern of up to 64 bits"), true
		}
		shift := 64 - bits
		text := strconv.FormatUint(raw<<shift>>shift, 10)
		if method == "asIntN" {
			text = strconv.FormatInt(int64(raw<<shift)>>shift, 10)
		}
		return "cast(" + name + ")(" + text + ")", true
	}
	if l.roundTripIntegerType(value) != "" {
		return "cast(" + name + ")(" + l.expression(value) + ")", true
	}
	if value.Kind == ast.KindCallExpression {
		shift := value.AsCallExpression()
		callee := unwrapParens(shift.Expression)
		if callee.Kind == ast.KindIdentifier && l.roundTripShifts[l.declarationForName(callee)] {
			args := value.Arguments()
			if len(args) == 4 && len(value.TypeArguments()) == 0 && value.Flags&ast.NodeFlagsOptionalChain == 0 &&
				l.roundTripIntegerType(args[0]) == name && l.roundTripIntegerType(args[1]) == name &&
				bigIntLiteral(args[2], strconv.Itoa(bits)) && (args[3].Kind == ast.KindTrueKeyword || args[3].Kind == ast.KindFalseKeyword) {
				operator := " << "
				if args[3].Kind == ast.KindTrueKeyword {
					operator = " >> "
				}
				return "(" + l.expression(args[0]) + operator + l.expression(args[1]) + ")", true
			}
			return l.fail(value, "roundtrip.integer_shift", "expected native shift operands, their exact width, and a constant direction"), true
		}
	}
	if value.Kind == ast.KindBinaryExpression {
		binary := value.AsBinaryExpression()
		kind := binary.OperatorToken.Kind
		switch kind {
		case ast.KindPlusToken, ast.KindMinusToken, ast.KindAsteriskToken, ast.KindSlashToken, ast.KindPercentToken,
			ast.KindAmpersandToken, ast.KindBarToken, ast.KindCaretToken:
			if l.roundTripIntegerType(binary.Left) == name && l.roundTripIntegerType(binary.Right) == name {
				return "(" + l.expression(binary.Left) + " " + scanner.TokenToString(kind) + " " + l.expression(binary.Right) + ")", true
			}
		}
	}
	if value.Kind == ast.KindPrefixUnaryExpression {
		unary := value.AsPrefixUnaryExpression()
		if l.roundTripIntegerType(unary.Operand) == name && (unary.Operator == ast.KindMinusToken || unary.Operator == ast.KindTildeToken) {
			return "(" + scanner.TokenToString(unary.Operator) + l.expression(unary.Operand) + ")", true
		}
	}
	return l.fail(value, "roundtrip.integer_expression", "expected a fixed-width operand or a single integer operation"), true
}

// Only a proved fixed-width operation can use the native arithmetic path.
// A surrounding try may observe BigInt's zero-divisor RangeError instead of
// the native trap, so exception analysis selects those operations separately.
func (l *lowerer) roundTripDivision(node *ast.Node) (*ast.BinaryExpression, string) {
	if !l.roundTrip || node.Kind != ast.KindCallExpression || node.Flags&ast.NodeFlagsOptionalChain != 0 {
		return nil, ""
	}
	callee := unwrapParens(node.Expression())
	if callee.Kind != ast.KindPropertyAccessExpression || !l.standardValue(callee.Expression(), "BigInt") {
		return nil, ""
	}
	method := callee.Name().Text()
	args := node.Arguments()
	if (method != "asIntN" && method != "asUintN") || len(args) != 2 || args[0].Kind != ast.KindNumericLiteral {
		return nil, ""
	}
	bits, _ := strconv.Atoi(args[0].Text())
	if bits != 8 && bits != 16 && bits != 32 && bits != 64 {
		return nil, ""
	}
	name := "u" + strconv.Itoa(bits)
	if method == "asIntN" {
		name = "s" + strconv.Itoa(bits)
	}
	value := unwrapParens(args[1])
	if value.Kind != ast.KindBinaryExpression {
		return nil, ""
	}
	binary := value.AsBinaryExpression()
	if (binary.OperatorToken.Kind != ast.KindSlashToken && binary.OperatorToken.Kind != ast.KindPercentToken) ||
		l.roundTripIntegerType(binary.Left) != name || l.roundTripIntegerType(binary.Right) != name {
		return nil, ""
	}
	return binary, name
}

func (l *lowerer) stageDivision(node *ast.Node) {
	binary, name := l.roundTripDivision(node)
	if binary == nil || l.handler == nil {
		l.fail(node, "lower.exceptions.analysis", "exception analysis selected an unproved integer division")
		return
	}
	h := l.handler
	h.values++
	value := "__ts_division_" + strconv.Itoa(h.values)
	left, right := value+"_left", value+"_right"
	l.line(node, left+": "+name+" = "+l.expression(binary.Left))
	l.line(node, right+": "+name+" = "+l.expression(binary.Right))
	l.line(node, value+": "+name)
	l.line(node, "if "+right+" == 0 {")
	h.status = true
	l.line(node, "__ts_division_context := __ts_closures.ModuleRealm()")
	l.line(node, "__ts_division_realm := __ts_classes.ModuleClassRealm()")
	l.line(node, "if __ts_division_context == null || __ts_division_realm == null { __ts_closures.AbortUncaught(__ts_division_context, *__ts_status) }")
	l.line(node, "__ts_classes.ThrowError(__ts_division_context, __ts_division_realm.intrinsics.rangeErrorPrototype, "+l.site(node)+", \"Division by zero\", *__ts_status)")
	l.routeThrow(node, "__ts_status.value", "__ts_status.site")
	l.line(node, "} else {")
	l.line(node, value+" = "+left+" "+scanner.TokenToString(binary.OperatorToken.Kind)+" "+right)
	l.line(node, "}")
	h.staged[node] = value
}

func bigIntLiteral(node *ast.Node, value string) bool {
	node = unwrapParens(node)
	return node.Kind == ast.KindBigIntLiteral && jsnum.ParsePseudoBigInt(node.Text()) == value
}

// Prove the complete checked-shift helper before replacing any call with a
// native instruction. Names alone, a round-trip marker, or a partly matching
// guard cannot justify discarding authored code or its effects.
func (l *lowerer) roundTripShiftDeclaration(node *ast.Node) bool {
	if !l.roundTrip || node.Kind != ast.KindFunctionDeclaration || node.Name() == nil || node.ModifierFlags() != 0 ||
		node.AsFunctionDeclaration().AsteriskToken != nil || len(node.TypeParameters()) != 0 ||
		node.Type() == nil || node.Type().Kind != ast.KindBigIntKeyword || node.Body() == nil || node.Body().Kind != ast.KindBlock ||
		l.declarationForName(node.Name()) != node {
		return false
	}
	parameters := node.Parameters()
	if len(parameters) != 4 {
		return false
	}
	for index, parameter := range parameters {
		spec := parameter.AsParameterDeclaration()
		kind := ast.KindBigIntKeyword
		if index == 3 {
			kind = ast.KindBooleanKeyword
		}
		if spec.Name() == nil || spec.Name().Kind != ast.KindIdentifier || spec.Type == nil || spec.Type.Kind != kind ||
			spec.Initializer != nil || spec.QuestionToken != nil || spec.DotDotDotToken != nil || parameter.ModifierFlags() != 0 {
			return false
		}
	}
	isParameter := func(value *ast.Node, index int) bool {
		value = unwrapParens(value)
		return value.Kind == ast.KindIdentifier && l.declarationForName(value) == parameters[index]
	}
	statements := node.Body().Statements()
	if len(statements) != 2 || statements[0].Kind != ast.KindIfStatement || statements[1].Kind != ast.KindReturnStatement {
		return false
	}
	guard := statements[0].AsIfStatement()
	condition := unwrapParens(guard.Expression)
	if guard.ElseStatement != nil || condition.Kind != ast.KindBinaryExpression || condition.AsBinaryExpression().OperatorToken.Kind != ast.KindBarBarToken {
		return false
	}
	conditionParts := condition.AsBinaryExpression()
	lower, upper := unwrapParens(conditionParts.Left), unwrapParens(conditionParts.Right)
	if lower.Kind != ast.KindBinaryExpression || upper.Kind != ast.KindBinaryExpression {
		return false
	}
	lo, hi := lower.AsBinaryExpression(), upper.AsBinaryExpression()
	if lo.OperatorToken.Kind != ast.KindLessThanToken || !isParameter(lo.Left, 1) || !bigIntLiteral(lo.Right, "0") ||
		hi.OperatorToken.Kind != ast.KindGreaterThanEqualsToken || !isParameter(hi.Left, 1) || !isParameter(hi.Right, 2) {
		return false
	}
	trap := guard.ThenStatement
	if trap.Kind != ast.KindThrowStatement || trap.Expression().Kind != ast.KindNewExpression {
		return false
	}
	exception := trap.Expression()
	if !l.standardValue(exception.Expression(), "Error") || len(exception.TypeArguments()) != 0 || len(exception.Arguments()) != 1 ||
		exception.Arguments()[0].Kind != ast.KindStringLiteral || exception.Arguments()[0].Text() != "zi2ts.runtime: invalid shift count" {
		return false
	}
	result := statements[1].Expression()
	if result == nil || unwrapParens(result).Kind != ast.KindConditionalExpression {
		return false
	}
	choice := unwrapParens(result).AsConditionalExpression()
	if !isParameter(choice.Condition, 3) {
		return false
	}
	for index, branch := range []*ast.Node{choice.WhenTrue, choice.WhenFalse} {
		branch = unwrapParens(branch)
		if branch.Kind != ast.KindBinaryExpression {
			return false
		}
		binary := branch.AsBinaryExpression()
		operator := ast.KindGreaterThanGreaterThanToken
		if index == 1 {
			operator = ast.KindLessThanLessThanToken
		}
		if binary.OperatorToken.Kind != operator || !isParameter(binary.Left, 0) || !isParameter(binary.Right, 1) {
			return false
		}
	}
	return true
}

func (l *lowerer) collectRoundTripShifts() {
	if l.exceptions != nil && len(l.exceptions.nativeTrapCaught) != 0 {
		var check func(*ast.Node) bool
		check = func(node *ast.Node) bool {
			if l.exceptions.nativeTrapCaught[node] {
				l.fail(node, "roundtrip.integer_shift", "native shift traps cannot be caught or intercepted by TypeScript try statements")
				return true
			}
			return node.ForEachChild(check)
		}
		if check(l.file.AsNode()) {
			return
		}
	}
	if !l.roundTrip {
		return
	}
	for _, node := range l.file.Statements.Nodes {
		if l.roundTripShiftDeclaration(node) {
			if l.roundTripShifts == nil {
				l.roundTripShifts = make(map[*ast.Node]bool)
			}
			l.roundTripShifts[node] = true
		}
	}
	if len(l.roundTripShifts) == 0 {
		return
	}
	var visit func(*ast.Node) bool
	visit = func(node *ast.Node) bool {
		if node.Kind == ast.KindIdentifier {
			if declaration := l.declarationForName(node); l.roundTripShifts[declaration] && node != declaration.Name() {
				callee := node
				for callee.Parent != nil && callee.Parent.Kind == ast.KindParenthesizedExpression {
					callee = callee.Parent
				}
				call := callee.Parent
				if call == nil || call.Kind != ast.KindCallExpression || call.Expression() != callee {
					l.fail(node, "roundtrip.integer_shift", "checked shift helpers must be called directly inside a native-width conversion")
					return true
				}
				value := call
				for value.Parent != nil && value.Parent.Kind == ast.KindParenthesizedExpression {
					value = value.Parent
				}
				outer := value.Parent
				if outer == nil || outer.Kind != ast.KindCallExpression || len(outer.Arguments()) != 2 || outer.Arguments()[1] != value ||
					outer.Expression().Kind != ast.KindPropertyAccessExpression || !l.standardValue(outer.Expression().Expression(), "BigInt") ||
					(outer.Expression().Name().Text() != "asIntN" && outer.Expression().Name().Text() != "asUintN") {
					l.fail(node, "roundtrip.integer_shift", "checked shift helpers require a native-width conversion")
					return true
				}
			}
		}
		return node.ForEachChild(visit)
	}
	visit(l.file.AsNode())
}

func (l *lowerer) roundTripIntegerType(node *ast.Node) string {
	node = unwrapParens(node)
	if node.Kind != ast.KindIdentifier {
		return ""
	}
	decl := l.declarationForName(node)
	if decl == nil || decl.Kind != ast.KindVariableDeclaration && decl.Kind != ast.KindParameter {
		return ""
	}
	typ := decl.Type()
	if typ == nil || typ.Kind != ast.KindTypeReference {
		return ""
	}
	return l.roundTripIntegerTypeName(typ.AsTypeReferenceNode().TypeName)
}

func (l *lowerer) roundTripIntegerTypeName(name *ast.Node) string {
	if !l.roundTrip || name.Kind != ast.KindIdentifier {
		return ""
	}
	decl := l.declarationForName(name)
	if roundTripIntegerAlias(decl) && ast.GetSourceFileOfNode(decl) == l.file {
		return decl.Name().Text()
	}
	return ""
}
