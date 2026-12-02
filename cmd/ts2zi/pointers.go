package main

import (
	"github.com/microsoft/TypeScript/tsc/internal/ast"
	"github.com/microsoft/TypeScript/tsc/internal/checker"
)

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
