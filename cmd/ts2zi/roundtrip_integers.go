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
