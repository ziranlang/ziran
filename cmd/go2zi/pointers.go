package main

import (
	"go/ast"
	"go/token"
	"go/types"
	"strings"
)

// A native typed-pointer conversion exports through one unsafe.Pointer call.
// Recover the entire conversion; arbitrary unsafe operations remain rejected.
func (c *converter) pointerCast(call *ast.CallExpr) ast.Expr {
	if !c.active.generated || !c.info.Types[call.Fun].IsType() || len(call.Args) != 1 {
		return nil
	}
	if _, ok := c.info.TypeOf(call).Underlying().(*types.Pointer); !ok {
		return nil
	}
	bridge, ok := ast.Unparen(call.Args[0]).(*ast.CallExpr)
	if !ok || len(bridge.Args) != 1 || bridge.Ellipsis.IsValid() {
		return nil
	}
	pkg, name := c.symbol(bridge.Fun)
	if pkg != "unsafe" || name != "Pointer" {
		return nil
	}
	if _, ok := c.info.TypeOf(bridge.Args[0]).Underlying().(*types.Pointer); !ok {
		return nil
	}
	return bridge.Args[0]
}

// Native pointer indexing stages an index and bounds unsafe.Slice to index+1.
// Require that complete shape rather than converting a general unsafe view.
func (c *converter) pointerIndex(index *ast.IndexExpr) (ast.Expr, ast.Expr) {
	if !c.active.generated {
		return nil, nil
	}
	view, ok := ast.Unparen(index.X).(*ast.CallExpr)
	if !ok || len(view.Args) != 2 || view.Ellipsis.IsValid() {
		return nil, nil
	}
	pkg, name := c.symbol(view.Fun)
	if pkg != "unsafe" || name != "Slice" {
		return nil, nil
	}
	if _, ok := c.info.TypeOf(view.Args[0]).Underlying().(*types.Pointer); !ok {
		return nil, nil
	}
	bound, ok := ast.Unparen(view.Args[1]).(*ast.BinaryExpr)
	if !ok || bound.Op != token.ADD {
		return nil, nil
	}
	if one, ok := intValue(c, bound.Y); !ok || one != 1 {
		return nil, nil
	}
	cast, ok := ast.Unparen(bound.X).(*ast.CallExpr)
	if !ok || len(cast.Args) != 1 || !c.info.Types[cast.Fun].IsType() || c.info.TypeOf(cast) != types.Typ[types.Int] {
		return nil, nil
	}
	id := ident(index.Index)
	if id == nil || !strings.HasPrefix(id.Name, "value_") || !sameExpr(c, cast.Args[0], id) || c.uses[c.object(id)] != 2 {
		return nil, nil
	}
	variable, ok := c.object(id).(*types.Var)
	if !ok || variable.Parent() == nil || variable.Parent() == c.pkg.Scope() || variable.IsField() {
		return nil, nil
	}
	return view.Args[0], index.Index
}

// Fold only constant index staging. No reads, calls or possible panics move
// across the pointer evaluation or a short-circuit boundary.
func (c *converter) pointerIndexTemporaries(stmts []ast.Stmt) int {
	var values []*ast.Ident
	initial := make(map[types.Object]ast.Expr)
	for _, stmt := range stmts {
		assign, ok := stmt.(*ast.AssignStmt)
		if !ok || assign.Tok != token.DEFINE || len(assign.Lhs) != 1 || len(assign.Rhs) != 1 {
			break
		}
		id := ident(assign.Lhs[0])
		if id == nil || !strings.HasPrefix(id.Name, "value_") || c.uses[c.object(id)] != 2 {
			break
		}
		if n, ok := intValue(c, assign.Rhs[0]); !ok || n < 0 {
			break
		}
		values = append(values, id)
		initial[c.object(id)] = assign.Rhs[0]
	}
	if len(values) == 0 || len(values) == len(stmts) {
		return 0
	}
	uses := make(map[types.Object]int)
	ast.Inspect(stmts[len(values)], func(node ast.Node) bool {
		if index, ok := node.(*ast.IndexExpr); ok {
			if pointer, subscript := c.pointerIndex(index); pointer != nil {
				uses[c.object(ident(subscript))]++
			}
		}
		return true
	})
	for _, id := range values {
		if uses[c.object(id)] != 1 {
			return 0
		}
	}
	for _, id := range values {
		obj := c.object(id)
		c.bindings[obj] = binding{name: c.expr(initial[obj])}
	}
	return len(values)
}
