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
