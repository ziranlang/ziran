package main

import (
	"fmt"
	"go/ast"
	"go/token"
	"go/types"
	"io"
	"strings"
)

// A switch has its own break target, but continue belongs to a real enclosing
// loop. Nested switches propagate that request until their one-shot wrappers
// have exited. enterLoop clears this frame while emitting a real nested loop.
type nativeSwitchControl struct {
	exit, next string
	continued  bool
}

func (c *converter) nativeSwitchContinue(out io.Writer, depth int, post ast.Stmt) {
	if control := c.nativeSwitch; control != nil {
		control.continued = true
		writeLine(out, depth, control.next+" = true")
		writeLine(out, depth, "break "+control.exit+";")
		return
	}
	// The for-clause post executes in the checked enclosing scope exactly once.
	if post != nil {
		c.statement(post, out, depth, nil)
	}
	writeLine(out, depth, "continue;")
}

func (c *converter) nativeSwitchStatement(s *ast.SwitchStmt, label *ast.Ident, out io.Writer, depth int, post ast.Stmt) {
	writeLine(out, depth, "{")
	depth++
	if s.Init != nil {
		c.statement(s.Init, out, depth, nil)
	}
	var tag ast.Expr
	if s.Tag != nil {
		typ := types.Default(c.info.TypeOf(s.Tag))
		name := c.fresh("go_switch_tag_")
		writeLine(out, depth, name+": "+c.typename(typ, s.Tag)+" = "+c.managedRoot(c.exprAs(s.Tag, typ), typ))
		tag = c.managedResultReference(typ, name, s.Tag)
	}
	selected := c.fresh("go_switch_case_")
	writeLine(out, depth, selected+": s64 = -1")
	fallback := -1
	for i, stmt := range s.Body.List {
		clause := stmt.(*ast.CaseClause)
		if len(clause.List) == 0 {
			fallback = i
			continue
		}
		conditions := make([]string, len(clause.List))
		for j, value := range clause.List {
			if tag == nil {
				conditions[j] = "(" + c.expr(value) + ")"
				continue
			}
			equal := &ast.BinaryExpr{X: tag, OpPos: value.Pos(), Op: token.EQL, Y: value}
			c.info.Types[equal] = types.TypeAndValue{Type: types.Typ[types.Bool]}
			conditions[j] = "(" + c.expr(equal) + ")"
		}
		// Both the clause guard and its alternatives short circuit. A matching
		// constant must not move before an earlier call or evaluate a later call.
		writeLine(out, depth, "if "+selected+" < 0 {")
		writeLine(out, depth+1, "if "+strings.Join(conditions, " || ")+" { "+selected+" = "+fmt.Sprint(i)+" }")
		writeLine(out, depth, "}")
	}
	if fallback >= 0 {
		writeLine(out, depth, "if "+selected+" < 0 { "+selected+" = "+fmt.Sprint(fallback)+" }")
	}
	control := &nativeSwitchControl{exit: c.fresh("go_switch_active_"), next: c.fresh("go_switch_continue_")}
	previous := c.nativeSwitch
	c.nativeSwitch = control
	defer func() { c.nativeSwitch = previous }()
	if label != nil {
		c.bindLoop(label, control.exit)
		defer delete(c.labels, c.object(label))
	}
	writeLine(out, depth, control.next+": bool = false")
	writeLine(out, depth, "while "+control.exit+" := "+selected+" >= 0 {")
	for i, stmt := range s.Body.List {
		clause := stmt.(*ast.CaseClause)
		body := clause.Body
		falls := false
		end := len(body)
		for end > 0 {
			if _, empty := body[end-1].(*ast.EmptyStmt); !empty {
				break
			}
			end--
		}
		if end > 0 {
			if branch, ok := body[end-1].(*ast.BranchStmt); ok && branch.Tok == token.FALLTHROUGH {
				body = body[:end-1]
				falls = true
			}
		}
		writeLine(out, depth+1, "if "+selected+" == "+fmt.Sprint(i)+" {")
		c.block(body, out, depth+2, post)
		if falls {
			writeLine(out, depth+2, selected+" = "+fmt.Sprint(i+1))
		} else {
			writeLine(out, depth+2, "break "+control.exit+";")
		}
		writeLine(out, depth+1, "}")
	}
	writeLine(out, depth+1, "break "+control.exit+";")
	writeLine(out, depth, "}")
	c.nativeSwitch = previous
	if control.continued {
		writeLine(out, depth, "if "+control.next+" {")
		c.nativeSwitchContinue(out, depth+1, post)
		writeLine(out, depth, "}")
	}
	name := ""
	if label != nil {
		name = label.Name
	}
	if c.nativeSwitchTerminates(s, name) {
		writeLine(out, depth, "unreachable;")
	}
	writeLine(out, depth-1, "}")
}

// The one-shot wrapper obscures Go's checked return proof. Restore that proof
// only for exhaustive switches whose clauses terminate without exiting them.
func (c *converter) nativeSwitchTerminates(s *ast.SwitchStmt, label string) bool {
	exhaustive := false
	for _, stmt := range s.Body.List {
		clause := stmt.(*ast.CaseClause)
		exhaustive = exhaustive || clause.List == nil
		if !c.nativeListTerminates(clause.Body) || nativeBreaks(clause, label) {
			return false
		}
	}
	return exhaustive
}

// A Go type switch dispatches on the guard dynamic type. Lower it through
// the checked comma-ok assertions and share the switch break/continue frame,
// so breaks inside cases still exit only the switch.
func (c *converter) nativeTypeSwitchStatement(s *ast.TypeSwitchStmt, label *ast.Ident, out io.Writer, depth int, post ast.Stmt) {
	assert := c.typeSwitchGuard(s)
	if assert == nil {
		return
	}
	guardType := c.info.TypeOf(assert.X)
	iface, _ := guardType.Underlying().(*types.Interface)
	if iface == nil {
		c.fail(s, "type switch guard requires a checked interface expression")
		return
	}
	writeLine(out, depth, "{")
	depth++
	if s.Init != nil {
		c.statement(s.Init, out, depth, nil)
	}
	// The guard expression evaluates exactly once, before any case test.
	value := c.fresh("go_type_switch_value_")
	writeLine(out, depth, value+": "+c.typename(guardType, assert.X)+" = "+c.managedRoot(c.exprAs(assert.X, guardType), guardType))
	// The hidden reference keeps the guard value rooted and reusable by the
	// checked assertion helpers without touching the authored AST.
	hidden := c.managedResultReference(guardType, value, assert.X)

	selected := c.fresh("go_type_switch_case_")
	writeLine(out, depth, selected+": s64 = -1")
	fallback := -1
	for i, stmt := range s.Body.List {
		clause := stmt.(*ast.CaseClause)
		if len(clause.List) == 0 {
			fallback = i
			continue
		}
		// Selection asserts lazily and in Go's order: every packet stays
		// inside the selected<0 guard, alternatives stop at the first match,
		// and no assertion runs once a clause matched.
		writeLine(out, depth, "if "+selected+" < 0 {")
		inner := depth + 1
		for j, want := range clause.List {
			condition := ""
			if c.info.Types[want].IsNil() {
				// case nil matches only a nil interface value. The dynamic
				// record carries a null type exactly when the box is nil.
				if iface.Empty() {
					condition = value + ".type == null"
				} else {
					condition = value + ".tab == null"
				}
			} else {
				packet := c.fresh("go_type_switch_assertion_")
				assertion := &ast.TypeAssertExpr{X: hidden, Type: want, Lparen: want.Pos(), Rparen: want.End()}
				writeLine(out, inner, packet+" := "+c.managedAssertion(assertion, true))
				condition = packet + ".ok"
			}
			if j == len(clause.List)-1 {
				writeLine(out, inner, "if "+condition+" { "+selected+" = "+fmt.Sprint(i)+" }")
				break
			}
			writeLine(out, inner, "if "+condition+" { "+selected+" = "+fmt.Sprint(i)+" } else {")
			inner++
		}
		for inner > depth+1 {
			inner--
			writeLine(out, inner, "}")
		}
		writeLine(out, depth, "}")
	}
	if fallback >= 0 {
		writeLine(out, depth, "if "+selected+" < 0 { "+selected+" = "+fmt.Sprint(fallback)+" }")
	}
	control := &nativeSwitchControl{exit: c.fresh("go_switch_active_"), next: c.fresh("go_switch_continue_")}
	previous := c.nativeSwitch
	c.nativeSwitch = control
	defer func() { c.nativeSwitch = previous }()
	if label != nil {
		c.bindLoop(label, control.exit)
		defer delete(c.labels, c.object(label))
	}
	writeLine(out, depth, control.next+": bool = false")
	writeLine(out, depth, "while "+control.exit+" := "+selected+" >= 0 {")
	for i, stmt := range s.Body.List {
		clause := stmt.(*ast.CaseClause)
		writeLine(out, depth+1, "if "+selected+" == "+fmt.Sprint(i)+" {")
		c.typeSwitchBinding(clause, hidden, value, guardType, c.typeSwitchClauseBinder(clause), out, depth+2)
		c.block(clause.Body, out, depth+2, post)
		writeLine(out, depth+2, "break "+control.exit+";")
		writeLine(out, depth+1, "}")
	}
	writeLine(out, depth+1, "break "+control.exit+";")
	writeLine(out, depth, "}")
	c.nativeSwitch = previous
	if control.continued {
		writeLine(out, depth, "if "+control.next+" {")
		c.nativeSwitchContinue(out, depth+1, post)
		writeLine(out, depth, "}")
	}
	name := ""
	if label != nil {
		name = label.Name
	}
	if c.nativeTypeSwitchTerminates(s, name) {
		writeLine(out, depth, "unreachable;")
	}
	writeLine(out, depth-1, "}")
}

// The guard is either x.(type) or v := x.(type); nothing else type checks.
func (c *converter) typeSwitchGuard(s *ast.TypeSwitchStmt) *ast.TypeAssertExpr {
	switch assign := s.Assign.(type) {
	case *ast.ExprStmt:
		if assert, ok := ast.Unparen(assign.X).(*ast.TypeAssertExpr); ok && assert.Type == nil {
			return assert
		}
	case *ast.AssignStmt:
		if assign.Tok == token.DEFINE && len(assign.Lhs) == 1 && len(assign.Rhs) == 1 {
			if assert, ok := ast.Unparen(assign.Rhs[0]).(*ast.TypeAssertExpr); ok && assert.Type == nil {
				if ident(assign.Lhs[0]) != nil {
					return assert
				}
			}
		}
	}
	c.fail(s, "type switch guard requires a checked x.(type) expression")
	return nil
}

// Go declares the binder separately in every clause. go/types records each
// clause variable in Implicits with that clause's bound type, so binding
// and reference names agree. An unreferenced binder binds nothing here.
func (c *converter) typeSwitchClauseBinder(clause *ast.CaseClause) types.Object {
	if implicit, ok := c.info.Implicits[clause]; ok && implicit != nil {
		return implicit
	}
	return nil
}

// Go declares the binder separately in every clause. A single-type clause
// binds the packet extracted value; nil and multi-type clauses keep the
// guard interface value. Only the selected clause re-checks its own packet,
// as the checked conversion it needs for that case. Rooting mirrors the
// comma-ok assertion binding.
func (c *converter) typeSwitchBinding(clause *ast.CaseClause, hidden ast.Expr, value string, guardType types.Type, binder types.Object, out io.Writer, depth int) {
	if binder == nil || binder.Name() == "_" {
		return
	}
	if len(clause.List) != 1 || c.info.Types[clause.List[0]].IsNil() {
		if c.managedHeapBind(binder, value, out, depth) {
			return
		}
		writeLine(out, depth, c.ref(binder)+": "+c.typename(guardType, clause)+" = "+value+";")
		return
	}
	expected := c.info.TypeOf(clause.List[0])
	packet := c.fresh("go_type_switch_assertion_")
	assertion := &ast.TypeAssertExpr{X: hidden, Type: clause.List[0], Lparen: clause.List[0].Pos(), Rparen: clause.List[0].End()}
	writeLine(out, depth, packet+" := "+c.managedAssertion(assertion, true))
	extracted := c.managedRoot(packet+".value", expected)
	saved := c.fresh("go_type_switch_bound_")
	writeLine(out, depth, saved+" := "+extracted)
	if c.managedHeapBind(binder, saved, out, depth) {
		return
	}
	writeLine(out, depth, c.ref(binder)+": "+c.typename(expected, clause)+" = "+saved+";")
}

// A type switch proves termination only when every clause terminates, none
// breaks out of it, and one clause catches everything the others miss.
func (c *converter) nativeTypeSwitchTerminates(s *ast.TypeSwitchStmt, label string) bool {
	exhaustive := false
	for _, stmt := range s.Body.List {
		clause := stmt.(*ast.CaseClause)
		exhaustive = exhaustive || clause.List == nil
		if !c.nativeListTerminates(clause.Body) || nativeBreaks(clause, label) {
			return false
		}
	}
	return exhaustive
}

func (c *converter) nativeListTerminates(body []ast.Stmt) bool {
	for i := len(body) - 1; i >= 0; i-- {
		if _, empty := body[i].(*ast.EmptyStmt); !empty {
			return c.nativeStatementTerminates(body[i], "")
		}
	}
	return false
}

func (c *converter) nativeStatementTerminates(stmt ast.Stmt, label string) bool {
	switch s := stmt.(type) {
	case *ast.ReturnStmt:
		return true
	case *ast.BranchStmt:
		return s.Tok == token.FALLTHROUGH
	case *ast.LabeledStmt:
		return c.nativeStatementTerminates(s.Stmt, s.Label.Name)
	case *ast.BlockStmt:
		return c.nativeListTerminates(s.List)
	case *ast.ExprStmt:
		call, ok := ast.Unparen(s.X).(*ast.CallExpr)
		return ok && c.object(ident(call.Fun)) == types.Universe.Lookup("panic")
	case *ast.IfStmt:
		return s.Else != nil && c.nativeListTerminates(s.Body.List) && c.nativeStatementTerminates(s.Else, "")
	case *ast.ForStmt:
		return s.Cond == nil && !nativeBreaks(s.Body, label)
	case *ast.SwitchStmt:
		return c.nativeSwitchTerminates(s, label)
	case *ast.TypeSwitchStmt:
		return c.nativeTypeSwitchTerminates(s, label)
	}
	return false
}

type nativeBreakVisitor struct {
	label    string
	implicit bool
	found    *bool
}

func (v nativeBreakVisitor) Visit(node ast.Node) ast.Visitor {
	switch n := node.(type) {
	case *ast.FuncLit:
		return nil
	case *ast.BranchStmt:
		if n.Tok == token.BREAK && (n.Label == nil && v.implicit || n.Label != nil && n.Label.Name == v.label) {
			*v.found = true
		}
		return nil
	case *ast.ForStmt, *ast.RangeStmt, *ast.SwitchStmt, *ast.TypeSwitchStmt, *ast.SelectStmt:
		v.implicit = false
	}
	return v
}
func nativeBreaks(node ast.Node, label string) bool {
	found := false
	ast.Walk(nativeBreakVisitor{label: label, implicit: true, found: &found}, node)
	return found
}
