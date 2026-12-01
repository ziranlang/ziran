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

func (l *lowerer) nativeNull(node *ast.Node) string {
	if l.nativePointerType(l.check.GetContextualType(node, 0)) {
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
			if l.nativePointerType(l.check.GetTypeAtLocation(other)) {
				return "null"
			}
			if decl := l.declarationForName(other); decl != nil && decl.Type() != nil && l.nativePointerType(l.check.GetTypeAtLocation(decl.Type())) {
				return "null"
			}
		}
	}
	return l.fail(node, "native.null", "null requires a checked NativePtr storage type")
}
