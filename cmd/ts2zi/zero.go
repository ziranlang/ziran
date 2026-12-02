package main

import (
	"fmt"

	"github.com/microsoft/TypeScript/tsc/internal/ast"
	"github.com/microsoft/TypeScript/tsc/internal/checker"
	"github.com/microsoft/TypeScript/tsc/internal/jsnum"
)

func (l *lowerer) nativeZero(node *ast.Node) string {
	args := node.TypeArguments()
	if len(args) != 1 || len(node.Arguments()) != 0 {
		return l.fail(node, "native.zero_type", "nativeZero requires one explicit native storage type and no arguments")
	}
	t := l.check.GetTypeAtLocation(args[0])
	if t != nil && t.Flags()&checker.TypeFlagsTypeParameter != 0 && l.genericTypes != nil {
		if _, bound := l.genericTypes[t.Symbol()]; bound {
			// A generic record owns the binder and provides zero storage for
			// scalar and record instances alike. A non-generic factory cannot
			// refer to this procedure's type parameter.
			const key = "$generic"
			name := l.zeroFactories[key]
			if name == "" {
				name = fmt.Sprintf("__ts_zero_%d", len(l.aliases))
				l.aliases = append(l.aliases, emittedAlias{lines: []emittedLine{
					{l.span(node), name + " :: struct($T: Type) { value: T; }"},
				}})
				if l.zeroFactories == nil {
					l.zeroFactories = make(map[string]string)
				}
				l.zeroFactories[key] = name
			}
			return name + "(" + l.typeNode(args[0]) + ").{}.value"
		}
	}
	if !l.hasNativeZero(t, make(map[*checker.Type]bool)) {
		return l.fail(args[0], "native.zero_type", "no native zero value for "+l.check.TypeToString(t))
	}
	typeName := l.typeNode(args[0])
	if l.err != nil {
		return ""
	}
	name := l.zeroFactories[typeName]
	if name == "" {
		name = fmt.Sprintf("__ts_zero_%d", len(l.aliases))
		span := l.span(node)
		l.aliases = append(l.aliases, emittedAlias{lines: []emittedLine{
			{span, name + " :: () -> " + typeName + " {"},
			{span, "__ts_zero_value: " + typeName},
			{span, "return __ts_zero_value"},
			{span, "}"},
		}})
		if l.zeroFactories == nil {
			l.zeroFactories = make(map[string]string)
		}
		l.zeroFactories[typeName] = name
	}
	return name + "()"
}

func (l *lowerer) hasNativeZero(t *checker.Type, visiting map[*checker.Type]bool) bool {
	if t == nil || visiting[t] {
		return false
	}
	if t.Flags()&checker.TypeFlagsEnumLike != 0 {
		if t.IsNumberLiteral() {
			return t.AsLiteralType().Value() == jsnum.Number(0)
		}
		if t.Flags()&checker.TypeFlagsUnion != 0 {
			for _, value := range t.Types() {
				if value.IsNumberLiteral() && value.AsLiteralType().Value() == jsnum.Number(0) {
					return true
				}
			}
		}
		return false
	}
	if t.Flags()&(checker.TypeFlagsNumber|checker.TypeFlagsBigInt|checker.TypeFlagsBoolean|checker.TypeFlagsString) != 0 {
		return true
	}
	if t.IsUnion() && (l.nullableStorage(t) || zeroLiteralUnion(t)) {
		return true
	}
	visiting[t] = true
	defer delete(visiting, t)
	if l.nativeArrayType(t) {
		length := l.check.GetTypeOfPropertyOfType(t, "length")
		return (length != nil && length.IsNumberLiteral() && length.AsLiteralType().Value() == jsnum.Number(0)) ||
			l.hasNativeZero(l.check.GetTypeOfPropertyOfType(t, "0"), visiting)
	}
	if t.IsTupleType() {
		for _, element := range l.check.GetTypeArguments(t) {
			if !l.hasNativeZero(element, visiting) {
				return false
			}
		}
		return true
	}
	if l.check.IsArrayType(t) {
		return true
	}
	if t.Flags()&checker.TypeFlagsObject == 0 || len(l.check.GetSignaturesOfType(t, checker.SignatureKindCall)) != 0 ||
		len(l.check.GetSignaturesOfType(t, checker.SignatureKindConstruct)) != 0 {
		return false
	}
	properties := l.check.GetPropertiesOfType(t)
	emptyStorage := false
	for _, property := range properties {
		switch l.nativeStorageBrand(property) {
		case "nativeReference", "nativeOpaque":
			return false
		case "nativeEmptyStorage":
			emptyStorage = true
		}
	}
	if emptyStorage {
		return true
	}
	if len(l.check.GetIndexInfosOfType(t)) != 0 {
		return false
	}
	for _, property := range properties {
		if property.Flags()&ast.SymbolFlagsOptional == 0 && !l.hasNativeZero(l.check.GetTypeOfSymbol(property), visiting) {
			return false
		}
	}
	return true
}

func (l *lowerer) nativeStorageBrand(property *ast.Symbol) string {
	for _, decl := range property.Declarations() {
		name := decl.Name()
		if name != nil && name.Kind == ast.KindComputedPropertyName && ast.GetSourceFileOfNode(decl).FileName().AsString() == l.globals {
			key := name.AsComputedPropertyName().Expression
			if key.Kind == ast.KindIdentifier {
				return key.Text()
			}
		}
	}
	return ""
}

func zeroLiteralUnion(t *checker.Type) bool {
	zero := false
	for _, member := range t.Types() {
		switch {
		case member.IsNumberLiteral():
			zero = zero || member.AsLiteralType().Value() == jsnum.Number(0)
		case member.IsBigIntLiteral():
			zero = zero || member.AsLiteralType().Value().(jsnum.PseudoBigInt).String() == "0"
		default:
			return false
		}
	}
	return zero
}

func (l *lowerer) nativeZeroCall(value *ast.Node) bool {
	return value != nil && value.Kind == ast.KindCallExpression && l.contractName(value.Expression()) == "nativeZero" &&
		len(value.Arguments()) == 0
}
