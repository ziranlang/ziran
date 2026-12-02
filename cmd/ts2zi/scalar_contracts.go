package main

import "github.com/microsoft/TypeScript/tsc/internal/ast"

// Checked scalar operations preserve a native type parameter. Ordinary
// TypeScript arithmetic widens its result to number or bigint instead.
func (l *lowerer) scalarOperator(node *ast.Node, unary bool) string {
	if node.Kind != ast.KindStringLiteral {
		return l.fail(node, "contract.scalar_operator", "native scalar operations require a literal operator")
	}
	op := node.Text()
	if unary {
		switch op {
		case "+", "-", "~":
			return op
		}
	} else {
		switch op {
		case "+", "-", "*", "/", "%", "&", "|", "^", "<<", ">>":
			return op
		}
	}
	return l.fail(node, "contract.scalar_operator", "unsupported native scalar operator "+op)
}

func (l *lowerer) scalarOperand(node *ast.Node, types []*ast.Node) string {
	value := l.expression(node)
	if len(types) == 1 {
		return "cast(" + l.typeNode(types[0]) + ")(" + value + ")"
	}
	return value
}

func (l *lowerer) nativeScalarOperation(node *ast.Node, unary bool) string {
	args, types := node.Arguments(), node.TypeArguments()
	arity := 3
	if unary {
		arity = 2
	}
	if len(args) != arity || len(types) > 1 {
		return l.fail(node, "contract.scalar_arity", "native scalar operation has invalid arguments")
	}
	op := l.scalarOperator(args[0], unary)
	left := l.scalarOperand(args[1], types)
	if unary {
		return "(" + op + "(" + left + "))"
	}
	rightTypes := types
	if op == "<<" || op == ">>" {
		rightTypes = nil
	}
	return "(" + left + " " + op + " " + l.scalarOperand(args[2], rightTypes) + ")"
}

func (l *lowerer) scalarAssignment(node *ast.Node) {
	args := node.Arguments()
	if len(args) != 3 || len(node.TypeArguments()) != 0 {
		l.fail(node, "contract.scalar_assignment", "nativeScalarAssign requires an operator, native reference and value with an inferred storage type")
		return
	}
	op := l.scalarOperator(args[0], false)
	l.line(node, "(<<("+l.expression(args[1])+")) "+op+"= "+l.expression(args[2]))
}
