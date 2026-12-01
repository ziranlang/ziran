package main

import (
	"fmt"

	"github.com/microsoft/TypeScript/tsc/internal/ast"
	"github.com/microsoft/TypeScript/tsc/internal/checker"
)

type asyncExpressionPlan struct {
	node     *ast.Node
	value    string
	children []*asyncExpressionPlan
	span     [2]int
	await    int
}

func asyncExpressionRoot(node *ast.Node) *ast.Node {
	list := node
	switch node.Kind {
	case ast.KindExpressionStatement:
		return asyncAssignmentValue(node.Expression())
	case ast.KindReturnStatement, ast.KindThrowStatement:
		return node.Expression()
	case ast.KindVariableStatement:
		list = node.AsVariableStatement().DeclarationList
	}
	if list.Kind == ast.KindVariableDeclarationList {
		declarations := list.AsVariableDeclarationList().Declarations.Nodes
		if len(declarations) == 1 {
			return declarations[0].Initializer()
		}
	}
	if parent := node.Parent; parent != nil && parent.Kind == ast.KindForStatement {
		statement := parent.AsForStatement()
		if node == statement.Initializer || node == statement.Incrementor {
			return asyncAssignmentValue(node)
		}
	}
	return nil
}

func asyncAssignmentValue(node *ast.Node) *ast.Node {
	expression := unwrapParens(node)
	if expression.Kind == ast.KindBinaryExpression {
		binary := expression.AsBinaryExpression()
		if binary.OperatorToken.Kind == ast.KindEqualsToken && unwrapParens(binary.Left).Kind == ast.KindIdentifier {
			return binary.Right
		}
	}
	return node
}

func firstAwait(node *ast.Node) *ast.Node {
	var result *ast.Node
	var visit func(*ast.Node) bool
	visit = func(child *ast.Node) bool {
		if child.Kind == ast.KindAwaitExpression {
			result = child
			return true
		}
		return !ast.IsFunctionLike(child) && child.ForEachChild(visit)
	}
	visit(node)
	return result
}

func (l *lowerer) asyncExpressionChildren(node *ast.Node) []*ast.Node {
	if node.Flags&ast.NodeFlagsOptionalChain == 0 {
		switch node.Kind {
		case ast.KindAwaitExpression:
			if containsAwait(node.Expression()) {
				return []*ast.Node{node.Expression()}
			}
			return nil
		case ast.KindParenthesizedExpression, ast.KindSatisfiesExpression, ast.KindTypeOfExpression, ast.KindVoidExpression:
			return []*ast.Node{node.Expression()}
		case ast.KindBinaryExpression:
			binary := node.AsBinaryExpression()
			if !ast.IsAssignmentOperator(binary.OperatorToken.Kind) {
				return []*ast.Node{binary.Left, binary.Right}
			}
		case ast.KindPrefixUnaryExpression:
			unary := node.AsPrefixUnaryExpression()
			if unary.Operator != ast.KindPlusPlusToken && unary.Operator != ast.KindMinusMinusToken {
				return []*ast.Node{unary.Operand}
			}
		case ast.KindConditionalExpression:
			conditional := node.AsConditionalExpression()
			return []*ast.Node{conditional.Condition, conditional.WhenTrue, conditional.WhenFalse}
		case ast.KindCallExpression:
			callee := unwrapParens(node.Expression())
			if callee.Kind == ast.KindIdentifier && (l.closureDeclaredCallee(callee) != nil || l.closureImportedCallee(callee)) &&
				l.contractName(callee) == "" {
				return node.Arguments()
			}
			switch callee.Kind {
			case ast.KindIdentifier, ast.KindCallExpression, ast.KindArrowFunction, ast.KindFunctionExpression:
				if l.functionValueType(l.check.GetTypeAtLocation(callee)) {
					return append([]*ast.Node{node.Expression()}, node.Arguments()...)
				}
			}
		case ast.KindArrayLiteralExpression:
			var elements []*ast.Node
			for _, element := range node.Elements() {
				if element.Kind == ast.KindSpreadElement {
					l.fail(firstAwait(node), "lower.async.await_position", "an array spread needs an iterator state across await")
					return nil
				}
				if element.Kind != ast.KindOmittedExpression {
					elements = append(elements, element)
				}
			}
			return elements
		case ast.KindPropertyAccessExpression:
			return []*ast.Node{node.Expression()}
		case ast.KindElementAccessExpression:
			return []*ast.Node{node.Expression(), node.AsElementAccessExpression().ArgumentExpression}
		}
	}
	l.fail(firstAwait(node), "lower.async.await_position", "this expression cannot preserve its evaluation state across await")
	return nil
}

func (l *lowerer) asyncPlanExpression(node *ast.Node, a *asyncActivation) *asyncExpressionPlan {
	typ := l.check.GetTypeAtLocation(node)
	asyncCall := false
	if node.Kind == ast.KindCallExpression {
		if signature := l.check.GetResolvedSignature(node); signature != nil {
			asyncCall = asyncFunction(signature.Declaration())
		}
	}
	if !l.checkedValueType(typ) && !l.functionValueType(typ) && !l.valueTagged(typ) && !l.closureObjectType(typ) && !asyncCall &&
		!(node.Kind == ast.KindAwaitExpression && typ.Flags()&checker.TypeFlagsVoid != 0) {
		l.fail(node, "lower.async.expression_type", "saving an expression of type "+l.check.TypeToString(typ)+" across await requires a checked value representation")
		return nil
	}
	field := fmt.Sprintf("expression%d", len(a.fields))
	a.fields = append(a.fields, asyncField{field, l.scalarOperation("Value"), ".reference"})
	plan := &asyncExpressionPlan{node: node, value: "__ts_activation." + field}
	before := a.count
	if containsAwait(node) {
		children := l.asyncExpressionChildren(node)
		if l.err != nil {
			return nil
		}
		for _, child := range children {
			evaluation := l.asyncPlanExpression(child, a)
			if evaluation == nil {
				return nil
			}
			plan.children = append(plan.children, evaluation)
		}
		if node.Kind == ast.KindAwaitExpression {
			a.count++
			plan.await = a.count
		}
	}
	if a.count > before {
		plan.span = [2]int{before + 1, a.count}
	}
	return plan
}

func (l *lowerer) asyncPlannedValue(node *ast.Node) string {
	if l.async == nil {
		return ""
	}
	return l.async.values[node]
}

func (l *lowerer) asyncBranch(plan *asyncExpressionPlan, test string) string {
	condition := "(!__ts_resuming && " + test + ")"
	if plan.span[0] != 0 {
		condition += " || (__ts_resuming && " + l.asyncInRange(plan.span) + ")"
	}
	return condition
}

func (l *lowerer) asyncEmitExpression(plan *asyncExpressionPlan) {
	node := plan.node
	guard := "!__ts_resuming"
	if plan.span[0] != 0 {
		guard += " || " + l.asyncInRange(plan.span)
	}
	l.line(node, "if "+guard+" {")
	if !l.asyncLazyExpression(plan) {
		for _, child := range plan.children {
			l.asyncEmitExpression(child)
		}
		if plan.await != 0 {
			l.asyncSuspend(node, node.Expression(), plan.await)
			l.line(node, plan.value+" = job.input.value")
		} else {
			if l.containsThrowingCall(node) {
				l.stageExpression(node)
			}
			value := l.closureArgumentValue(node)
			l.line(node, plan.value+" = "+value)
			delete(l.handler.staged, node)
		}
	}
	l.line(node, "}")
	l.async.values[node] = plan.value
}

func (l *lowerer) asyncLazyExpression(plan *asyncExpressionPlan) bool {
	if len(plan.children) == 0 {
		return false
	}
	node := plan.node
	switch node.Kind {
	case ast.KindConditionalExpression:
		test, yes, no := plan.children[0], plan.children[1], plan.children[2]
		l.asyncEmitExpression(test)
		l.line(node, "if "+l.asyncBranch(yes, l.scalarOperation("ScalarTruthy")+"("+test.value+")")+" {")
		l.asyncEmitExpression(yes)
		l.line(yes.node, plan.value+" = "+yes.value)
		l.line(node, "} else {")
		l.asyncEmitExpression(no)
		l.line(no.node, plan.value+" = "+no.value)
		l.line(node, "}")
		return true
	case ast.KindBinaryExpression:
		op := node.AsBinaryExpression().OperatorToken.Kind
		if op != ast.KindAmpersandAmpersandToken && op != ast.KindBarBarToken && op != ast.KindQuestionQuestionToken {
			return false
		}
		left, right := plan.children[0], plan.children[1]
		l.asyncEmitExpression(left)
		test := l.scalarOperation("ScalarTruthy") + "(" + left.value + ")"
		if op == ast.KindBarBarToken {
			test = "!" + test
		} else if op == ast.KindQuestionQuestionToken {
			test = l.scalarOperation("Nullish") + "(" + left.value + ")"
		}
		l.line(node, "if "+l.asyncBranch(right, test)+" {")
		l.asyncEmitExpression(right)
		l.line(right.node, plan.value+" = "+right.value)
		l.line(node, "} else {")
		l.line(left.node, plan.value+" = "+left.value)
		l.line(node, "}")
		return true
	}
	return false
}

func (l *lowerer) asyncEvaluate(plan *asyncExpressionPlan) string {
	l.async.values = make(map[*ast.Node]string)
	l.asyncEmitExpression(plan)
	l.async.values = nil
	return plan.value
}

func (l *lowerer) asyncExpressionStatement(node *ast.Node, plan *asyncExpressionPlan) {
	value := l.asyncEvaluate(plan)
	if node.Kind == ast.KindThrowStatement {
		l.routeThrow(node, value, l.site(node))
		return
	}
	l.asyncStoreResult(node, value)
}
