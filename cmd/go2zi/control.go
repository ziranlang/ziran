package main

import (
	"go/ast"
	"go/constant"
	"go/token"
	"go/types"
	"maps"
)

// Recover the emitter's boolean staging without moving the right operand out
// of its conditional branch. Object identity and use counts rule out mutable
// user variables which merely happen to have a generated-looking name.
func (c *converter) shortCircuitTemporary(first, second, next ast.Stmt) bool {
	value, initial := generatedValue(first)
	if value == nil {
		return false
	}
	obj := c.object(value)
	if c.uses[obj] != 3 || !types.Identical(obj.Type(), types.Typ[types.Bool]) || !c.firstStatementRead(obj, next) {
		return false
	}
	branch, ok := second.(*ast.IfStmt)
	if !ok || branch.Init != nil || branch.Else != nil {
		return false
	}
	condition := ast.Unparen(branch.Cond)
	op := " && "
	if negation, ok := condition.(*ast.UnaryExpr); ok && negation.Op == token.NOT {
		op = " || "
		condition = ast.Unparen(negation.X)
	}
	if id := ident(condition); id == nil || c.object(id) != obj {
		return false
	}
	body := branch.Body.List
	if len(body) < 1 {
		return false
	}
	assign, ok := body[len(body)-1].(*ast.AssignStmt)
	if !ok || assign.Tok != token.ASSIGN || len(assign.Lhs) != 1 || len(assign.Rhs) != 1 {
		return false
	}
	if id := ident(assign.Lhs[0]); id == nil || c.object(id) != obj {
		return false
	}
	rhs := assign.Rhs[0]
	previous := maps.Clone(c.bindings)
	for i := 0; i+1 < len(body); i++ {
		if !c.inlineValueTemporary(body[i], body[i+1]) {
			c.bindings = previous
			return false
		}
	}
	left, right := c.exprAs(initial, obj.Type()), c.exprAs(rhs, obj.Type())
	c.bindings[obj] = binding{name: "(" + left + op + right + ")"}
	return true
}

// A condition with staged calls is emitted as an unconditional Go loop whose
// first operation exits when the condition is false. Restore that condition
// before translating the body, so it is evaluated on every iteration.
func (c *converter) loopCondition(body []ast.Stmt) (string, int) {
	previous := maps.Clone(c.bindings)
	matched := false
	defer func() {
		if !matched {
			c.bindings = previous
		}
	}()
	for i := 0; i < len(body); i++ {
		if guard, ok := body[i].(*ast.IfStmt); ok && guard.Init == nil && guard.Else == nil && len(guard.Body.List) == 1 {
			negation, ok := ast.Unparen(guard.Cond).(*ast.UnaryExpr)
			branch, exits := guard.Body.List[0].(*ast.BranchStmt)
			if ok && negation.Op == token.NOT && exits && branch.Tok == token.BREAK && branch.Label == nil {
				matched = true
				return c.expr(negation.X), i + 1
			}
		}
		if i+2 < len(body) && c.shortCircuitTemporary(body[i], body[i+1], body[i+2]) {
			i++
			continue
		}
		if i+1 < len(body) && c.inlineValueTemporary(body[i], body[i+1]) {
			continue
		}
		return "", 0
	}
	return "", 0
}

func (c *converter) firstStatementRead(obj types.Object, stmt ast.Stmt) bool {
	var next ast.Expr
	switch s := stmt.(type) {
	case *ast.ReturnStmt:
		if len(s.Results) == 1 {
			next = s.Results[0]
		}
	case *ast.IfStmt:
		if s.Init == nil {
			next = s.Cond
		}
	case *ast.DeclStmt:
		if group, ok := s.Decl.(*ast.GenDecl); ok && group.Tok == token.VAR && len(group.Specs) == 1 {
			if value, ok := group.Specs[0].(*ast.ValueSpec); ok && len(value.Names) == 1 && len(value.Values) == 1 {
				next = value.Values[0]
			}
		}
	case *ast.AssignStmt:
		if len(s.Lhs) == 1 && len(s.Rhs) == 1 && ident(s.Lhs[0]) != nil {
			next = s.Rhs[0]
		}
	}
	return c.firstRead(obj, next)
}

func (c *converter) firstRead(obj types.Object, exp ast.Expr) bool {
	if exp == nil {
		return false
	}
	switch e := ast.Unparen(exp).(type) {
	case *ast.Ident:
		return c.object(e) == obj
	case *ast.UnaryExpr:
		return e.Op != token.AND && c.firstRead(obj, e.X)
	case *ast.StarExpr:
		return c.firstRead(obj, e.X)
	case *ast.SelectorExpr:
		return c.firstRead(obj, e.X)
	case *ast.IndexExpr:
		return c.firstRead(obj, e.X)
	case *ast.SliceExpr:
		return c.firstRead(obj, e.X)
	case *ast.BinaryExpr:
		return c.firstRead(obj, e.X)
	case *ast.CompositeLit:
		if len(e.Elts) > 0 {
			first := e.Elts[0]
			if field, ok := first.(*ast.KeyValueExpr); ok {
				first = field.Value
			}
			return c.firstRead(obj, first)
		}
	case *ast.CallExpr:
		if c.info.Types[e.Fun].IsType() && len(e.Args) == 1 {
			return c.firstRead(obj, e.Args[0])
		}
		return c.firstRead(obj, e.Fun)
	}
	return false
}

func (c *converter) argumentRead(obj types.Object, stmt ast.Stmt) bool {
	call := statementCall(stmt)
	if call == nil {
		return false
	}
	_, function := c.callTarget(call).(*types.Func)
	pkg, _ := c.symbol(call.Fun)
	if !function && pkg == "" {
		return false
	}
	for _, arg := range call.Args {
		if c.firstRead(obj, arg) {
			return true
		}
		if !c.effectFree(arg) {
			return false
		}
	}
	return false
}

// A staged call can move into an argument when every preceding evaluation is
// a constant. Reading a variable earlier could observe a value that the call
// changes; evaluating a receiver or a checked expression could panic earlier.
func (c *converter) constantArgumentRead(obj types.Object, stmt ast.Stmt) bool {
	call := statementCall(stmt)
	if call == nil {
		return false
	}
	if !c.staticCall(call) {
		return false
	}
	for _, arg := range call.Args {
		if c.firstRead(obj, arg) {
			return true
		}
		if c.info.Types[arg].Value == nil {
			return false
		}
	}
	return false
}

func statementCall(stmt ast.Stmt) *ast.CallExpr {
	var expression ast.Expr
	switch s := stmt.(type) {
	case *ast.ExprStmt:
		expression = s.X
	case *ast.ReturnStmt:
		if len(s.Results) == 1 {
			expression = s.Results[0]
		}
	case *ast.AssignStmt:
		if len(s.Lhs) == 1 && len(s.Rhs) == 1 && ident(s.Lhs[0]) != nil && (s.Tok == token.ASSIGN || s.Tok == token.DEFINE) {
			expression = s.Rhs[0]
		}
	case *ast.DeclStmt:
		_, expression = generatedValue(s)
	}
	call, _ := ast.Unparen(expression).(*ast.CallExpr)
	return call
}

func (c *converter) staticCall(call *ast.CallExpr) bool {
	var target types.Object
	switch fun := ast.Unparen(call.Fun).(type) {
	case *ast.Ident:
		target = c.object(fun)
	case *ast.SelectorExpr:
		if c.info.Selections[fun] != nil {
			return false
		}
		target = c.object(fun.Sel)
	}
	_, ok := target.(*types.Func)
	return ok
}

// Restore consecutive captures only when they occupy the leading argument
// evaluations in exactly the captured order. Numeric Go conversions cannot
// panic; other argument operations must remain after all staged calls.
func (c *converter) inlineArgumentTemporaries(stmts []ast.Stmt) int {
	var values []*ast.Ident
	var initial []ast.Expr
	for _, stmt := range stmts {
		value, expression := generatedValue(stmt)
		if value == nil || c.uses[c.object(value)] != 1 {
			break
		}
		if _, array := c.object(value).Type().Underlying().(*types.Array); array {
			break
		}
		values = append(values, value)
		initial = append(initial, expression)
	}
	if len(values) < 2 || len(values) == len(stmts) {
		return 0
	}
	call := statementCall(stmts[len(values)])
	if call == nil || !c.staticCall(call) {
		return 0
	}
	next := 0
	for _, arg := range call.Args {
		if c.info.Types[arg].Value != nil {
			continue
		}
		for {
			cast, ok := ast.Unparen(arg).(*ast.CallExpr)
			if !ok || len(cast.Args) != 1 || !c.info.Types[cast.Fun].IsType() {
				break
			}
			scalar, basic := c.info.TypeOf(cast).Underlying().(*types.Basic)
			if !basic || scalar.Info()&types.IsNumeric == 0 {
				break
			}
			arg = cast.Args[0]
		}
		if !sameExpr(c, arg, values[next]) {
			return 0
		}
		next++
		if next == len(values) {
			for i, value := range values {
				c.bindings[c.object(value)] = binding{name: c.exprAs(initial[i], c.object(value).Type())}
			}
			return len(values)
		}
	}
	return 0
}

// This permits checks which panic, but no writes, callbacks, channel receives,
// or arbitrary calls. It is used only to move an otherwise effectless read.
func (c *converter) effectFree(exp ast.Expr) bool {
	switch e := ast.Unparen(exp).(type) {
	case *ast.Ident, *ast.BasicLit:
		return true
	case *ast.UnaryExpr:
		return e.Op != token.ARROW && c.effectFree(e.X)
	case *ast.BinaryExpr:
		return c.effectFree(e.X) && c.effectFree(e.Y)
	case *ast.CallExpr:
		if !c.info.Types[e.Fun].IsType() {
			callee := c.callTarget(e)
			if callee == nil || !c.helpers[callee] || (callee.Name() != "floatToInt" && callee.Name() != "shiftCount") {
				return false
			}
		}
		for _, arg := range e.Args {
			if !c.effectFree(arg) {
				return false
			}
		}
		return true
	}
	return false
}

func (c *converter) conditionalTemporary(first, second, next ast.Stmt) bool {
	value, initial := generatedValue(first)
	if value == nil {
		return false
	}
	obj := c.object(value)
	zero := c.info.Types[initial].Value
	if c.uses[obj] != 3 || zero == nil || (zero.Kind() != constant.Int && zero.Kind() != constant.Float) || constant.Sign(zero) != 0 || !c.firstStatementRead(obj, next) {
		return false
	}
	branch, ok := second.(*ast.IfStmt)
	if !ok || branch.Init != nil {
		return false
	}
	other, ok := branch.Else.(*ast.BlockStmt)
	if !ok {
		return false
	}
	// Check both branches before publishing any temporary substitutions.
	type capture struct {
		object types.Object
		value  ast.Expr
	}
	var captures []capture
	branchValue := func(body []ast.Stmt) ast.Expr {
		if len(body) < 1 || len(body) > 2 {
			return nil
		}
		assign, ok := body[len(body)-1].(*ast.AssignStmt)
		if !ok || assign.Tok != token.ASSIGN || len(assign.Lhs) != 1 || len(assign.Rhs) != 1 {
			return nil
		}
		if id := ident(assign.Lhs[0]); id == nil || c.object(id) != obj {
			return nil
		}
		if len(body) == 2 {
			id, exp := generatedValue(body[0])
			if id == nil || c.uses[c.object(id)] != 1 || !c.firstRead(c.object(id), assign.Rhs[0]) {
				return nil
			}
			captures = append(captures, capture{c.object(id), exp})
		}
		return assign.Rhs[0]
	}
	yes, no := branchValue(branch.Body.List), branchValue(other.List)
	if yes == nil || no == nil {
		return false
	}
	for _, capture := range captures {
		c.bindings[capture.object] = binding{name: c.exprAs(capture.value, capture.object.Type())}
	}
	condition := c.expr(branch.Cond)
	valueText := func(exp ast.Expr) string {
		// Returning or declaring an ifx supplies its checked result context. The
		// emitter casts its untyped constant arms to that context; explicit
		// source casts instead fold early and would change the exported Go.
		ret, returns := next.(*ast.ReturnStmt)
		contextual := returns && len(ret.Results) == 1 && types.Identical(c.resultType, obj.Type()) && sameExpr(c, ret.Results[0], value)
		if _, declaration := next.(*ast.DeclStmt); declaration {
			name, source := rangeDefinition(next)
			contextual = name != nil && types.Identical(c.object(name).Type(), obj.Type()) && sameExpr(c, source, value)
		}
		if contextual {
			call, converted := ast.Unparen(exp).(*ast.CallExpr)
			if converted && len(call.Args) == 1 && c.info.Types[call.Fun].IsType() && types.Identical(c.info.TypeOf(call), obj.Type()) {
				_, literal := ast.Unparen(call.Args[0]).(*ast.BasicLit)
				_, basic := obj.Type().(*types.Basic)
				if literal && basic && c.info.Types[call.Args[0]].Value != nil {
					return c.expr(call.Args[0])
				}
			}
		}
		return c.exprAs(exp, obj.Type())
	}
	a, b := valueText(yes), valueText(no)
	c.bindings[obj] = binding{name: "(ifx " + condition + " then " + a + " else " + b + ")"}
	return true
}
