package main

import (
	"github.com/microsoft/TypeScript/tsc/internal/ast"
	"github.com/microsoft/TypeScript/tsc/internal/checker"
	"strings"
)

// NativePtr and NativeRef lower to the same native pointer type. Keep explicit
// storage views with the checked declaration so subsequent API/source exports
// preserve the authored signature instead of inferring a different brand.
func (l *lowerer) preservePointerViews(node *ast.Node, name string) {
	completion := l.exceptions.throwing[node]
	first := 1
	if completion {
		first++
	}
	views := make([]byte, len(node.Parameters())+first)
	for index := range views {
		views[index] = '-'
	}
	if l.nativePointerType(l.check.GetReturnTypeOfSignature(l.check.GetSignatureFromDeclaration(node))) {
		views[0] = 'p'
	}
	for index, parameter := range node.Parameters() {
		if l.nativePointerType(l.declaredType(l.check.GetSymbolOfDeclaration(parameter))) {
			views[index+first] = 'p'
		}
	}
	if strings.IndexByte(string(views), 'p') >= 0 {
		l.output.pointerViews = append(l.output.pointerViews, functionPointerViews{l.procedureName(node, name), string(views)})
	}
}

func (l *lowerer) nativePointerType(t *checker.Type) bool {
	if t == nil || l.globals == "" {
		return false
	}
	if t.IsUnion() {
		for _, part := range t.Types() {
			if l.nativePointerType(part) {
				return true
			}
		}
		return false
	}
	if t.Flags()&checker.TypeFlagsObject != 0 {
		for _, property := range l.check.GetPropertiesOfType(t) {
			if l.nativeStorageBrand(property) == "nativePointer" {
				return true
			}
		}
	}
	return false
}

func (l *lowerer) nativeAlias(t *checker.Type, name string) bool {
	if t == nil || l.globals == "" {
		return false
	}
	alias := t.Alias()
	if alias == nil || alias.Symbol() == nil || alias.Symbol().Name() != name {
		return false
	}
	for _, decl := range alias.Symbol().Declarations() {
		if ast.GetSourceFileOfNode(decl).FileName().AsString() == l.globals {
			return true
		}
	}
	return false
}

func (l *lowerer) nullableProcedureType(t *checker.Type) bool {
	return l.nativeAlias(t, "NativeNullableProcedure")
}

func (l *lowerer) nullableReferenceType(t *checker.Type) bool {
	if t == nil || !t.IsUnion() || l.globals == "" {
		return false
	}
	nullable := false
	for _, part := range t.Types() {
		if part.Flags()&checker.TypeFlagsNull != 0 {
			nullable = true
			continue
		}
		if part.Flags()&checker.TypeFlagsUndefined != 0 {
			continue
		}
		branded := false
		for _, property := range l.check.GetPropertiesOfType(part) {
			if l.nativeStorageBrand(property) == "nativeReference" {
				branded = true
			}
		}
		if !branded {
			return false
		}
	}
	return nullable
}

func (l *lowerer) nullableStorage(t *checker.Type) bool {
	if t != nil && t.Flags()&checker.TypeFlagsSubstitution != 0 {
		return l.nullableStorage(t.AsSubstitutionType().BaseType())
	}
	return l.nativePointerType(t) || l.nullableProcedureType(t) || l.nullableReferenceType(t)
}

func (l *lowerer) nativeNull(node *ast.Node) string {
	if l.nullableStorage(l.check.GetContextualType(node, 0)) || l.nullableProperty(node) {
		return "null"
	}
	value := node
	for value.Parent != nil && value.Parent.Kind == ast.KindParenthesizedExpression {
		value = value.Parent
	}
	if value.Parent != nil && value.Parent.Kind == ast.KindConditionalExpression {
		conditional := value.Parent.AsConditionalExpression()
		if (conditional.WhenTrue == value || conditional.WhenFalse == value) && l.nullableStorage(l.check.GetTypeAtLocation(value.Parent)) {
			return "null"
		}
	}
	if value.Parent != nil && value.Parent.Kind == ast.KindBinaryExpression {
		comparison := value.Parent.AsBinaryExpression()
		if comparison.OperatorToken.Kind == ast.KindEqualsEqualsEqualsToken || comparison.OperatorToken.Kind == ast.KindExclamationEqualsEqualsToken {
			other := comparison.Right
			if other == value {
				other = comparison.Left
			}
			other = ast.SkipParentheses(other)
			if l.nullableStorage(l.check.GetTypeAtLocation(other)) || l.nullableStorage(l.declaredOperandType(other)) {
				return "null"
			}
			if decl := l.declarationForName(other); decl != nil && decl.Type() != nil && l.nullableStorage(l.check.GetTypeAtLocation(decl.Type())) {
				return "null"
			}
		}
	}
	return l.fail(node, "native.null", "null requires a checked NativePtr, NativeNullableRef or NativeNullableProcedure storage type")
}

func (l *lowerer) nullableProperty(node *ast.Node) bool {
	assignment := node.Parent
	if assignment == nil || assignment.Kind != ast.KindPropertyAssignment || assignment.Initializer() != node || assignment.Name().Kind != ast.KindIdentifier {
		return false
	}
	record := l.check.GetContextualType(assignment.Parent, 0)
	if record == nil {
		return false
	}
	property := l.check.GetPropertyOfType(l.check.RemoveMissingOrUndefinedType(record), assignment.Name().Text())
	if property == nil {
		return false
	}
	for _, decl := range property.Declarations() {
		if decl.Kind == ast.KindPropertySignature && decl.Type() != nil && l.nullableStorage(l.check.GetTypeAtLocation(decl.Type())) {
			return true
		}
	}
	return false
}
