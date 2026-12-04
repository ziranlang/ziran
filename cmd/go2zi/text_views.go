package main

import (
	"go/ast"
	"go/token"
	"go/types"
	"strings"
)

func byteSlice(t types.Type) bool {
	slice, ok := types.Unalias(t).(*types.Slice)
	return ok && types.Identical(slice.Elem(), types.Typ[types.Uint8])
}

// The owned form must be the checked Text record in Vec's exporting module.
// Matching only a field named Bytes would also accept unrelated Go records.
func (c *converter) ownedTextType(t types.Type) bool {
	named, ok := types.Unalias(t).(*types.Named)
	if !ok || named.Obj().Name() != "Text" {
		return false
	}
	record, ok := named.Underlying().(*types.Struct)
	if !ok || record.NumFields() != 1 || record.Field(0).Name() != "Bytes" {
		return false
	}
	vec, ok := types.Unalias(record.Field(0).Type()).(*types.Named)
	if !ok {
		return false
	}
	vector, ok := c.vectors[vec.Obj()]
	return ok && vector.elem == types.Typ[types.Uint8] && c.bindings[named.Obj()].module == vector.owner
}

func (c *converter) ownedTextBytes(exp ast.Expr) ast.Expr {
	field, ok := ast.Unparen(exp).(*ast.SelectorExpr)
	if !ok || field.Sel.Name != "Bytes" || !c.ownedTextType(c.info.TypeOf(field.X)) {
		return nil
	}
	return field.X
}

// Imported procedure result types retain their declaring module's spelling in
// checked IR. Use one alias for Text's owner across recovered modules so an
// explicit owned binding still regenerates the original Go short declaration.
func (c *converter) indexTextOwnership() {
	for obj, b := range c.bindings {
		if _, ok := obj.(*types.TypeName); !ok || !c.ownedTextType(obj.Type()) {
			continue
		}
		alias := c.fresh("GoModule_")
		for _, m := range c.modules {
			if m != b.module {
				m.imports[b.module] = alias
			}
		}
	}
}

func (c *converter) ownedTextInitializerType(exp ast.Expr, t types.Type) string {
	if call, ok := ast.Unparen(exp).(*ast.CallExpr); ok {
		if function := c.callTarget(call); function != nil {
			named := types.Unalias(t).(*types.Named)
			owner := c.bindings[named.Obj()]
			if c.bindings[function].module == owner.module && owner.module != c.active {
				return owner.name
			}
		}
	}
	return c.typename(t, exp)
}

// Validate the entire unsafe expression, resolving both package symbols and
// len by object identity. No other unsafe call is admitted by the converter.
func (c *converter) textViewObject(call *ast.CallExpr) types.Object {
	pkg, name := c.symbol(call.Fun)
	if pkg != "unsafe" || name != "String" || len(call.Args) != 2 || call.Ellipsis.IsValid() {
		return nil
	}
	data, ok := ast.Unparen(call.Args[0]).(*ast.CallExpr)
	if !ok || len(data.Args) != 1 || data.Ellipsis.IsValid() {
		return nil
	}
	if pkg, name := c.symbol(data.Fun); pkg != "unsafe" || name != "SliceData" {
		return nil
	}
	if source := c.vectorData(data.Args[0]); source != nil {
		id := ident(source)
		length, ok := ast.Unparen(call.Args[1]).(*ast.SelectorExpr)
		if id == nil || !ok || length.Sel.Name != "Count" || !sameExpr(c, length.X, id) {
			return nil
		}
		vec := c.vectors[types.Unalias(c.info.TypeOf(id)).(*types.Named).Obj()]
		if vec.elem != types.Typ[types.Uint8] {
			return nil
		}
		return c.object(id)
	}
	id := ident(data.Args[0])
	length, ok := ast.Unparen(call.Args[1]).(*ast.CallExpr)
	if id == nil || !byteSlice(c.info.TypeOf(id)) || !ok || len(length.Args) != 1 || length.Ellipsis.IsValid() || !sameExpr(c, length.Args[0], id) {
		return nil
	}
	if fn := ident(length.Fun); fn != nil && c.object(fn) == types.Universe.Lookup("len") {
		return c.object(id)
	}
	return nil
}

func (c *converter) textViewCapture(stmt ast.Stmt) (*ast.Ident, ast.Expr, ast.Expr) {
	if id, exp := generatedValue(stmt); id != nil && byteSlice(c.object(id).Type()) && c.uses[c.object(id)] == 2 {
		return id, exp, exp
	}
	assign, ok := stmt.(*ast.AssignStmt)
	if !ok || assign.Tok != token.DEFINE || len(assign.Lhs) != 1 || len(assign.Rhs) != 1 {
		return nil, nil, nil
	}
	id := ident(assign.Lhs[0])
	if id == nil || !strings.HasPrefix(id.Name, "value_") || c.uses[c.object(id)] != 2 {
		return nil, nil, nil
	}
	if text := c.ownedTextBytes(assign.Rhs[0]); text != nil {
		return id, assign.Rhs[0], text
	}
	return nil, nil, nil
}

func statementExpression(stmt ast.Stmt) ast.Expr {
	switch s := stmt.(type) {
	case *ast.IfStmt:
		if s.Init == nil {
			return s.Cond
		}
	case *ast.ReturnStmt:
		if len(s.Results) == 1 {
			return s.Results[0]
		}
	case *ast.AssignStmt:
		if len(s.Lhs) == 1 && ident(s.Lhs[0]) != nil && len(s.Rhs) == 1 && (s.Tok == token.ASSIGN || s.Tok == token.DEFINE) {
			return s.Rhs[0]
		}
	case *ast.DeclStmt:
		_, exp := generatedValue(s)
		return exp
	case *ast.ExprStmt:
		return s.X
	}
	return nil
}

func (c *converter) textViewStringValue(stmt ast.Stmt) (*ast.Ident, ast.Expr) {
	assign, ok := stmt.(*ast.AssignStmt)
	if !ok || assign.Tok != token.DEFINE || len(assign.Lhs) != 1 || len(assign.Rhs) != 1 {
		return nil, nil
	}
	id := ident(assign.Lhs[0])
	call, ok := ast.Unparen(assign.Rhs[0]).(*ast.CallExpr)
	if id == nil || !strings.HasPrefix(id.Name, "value_") || c.uses[c.object(id)] != 1 || !ok || c.textViewObject(call) == nil {
		return nil, nil
	}
	return id, assign.Rhs[0]
}

// Collapse captures only when their ordered reads, calls, checks and branch
// boundaries are identical after substitution. This includes consecutive byte
// views and their dependent string captures without moving reads across calls.
func (c *converter) textViewTemporaries(stmts []ast.Stmt) int {
	if c.usedNames["TextView"] != 0 {
		return 0
	}
	var values []*ast.Ident
	initial := make(map[types.Object]ast.Expr)
	views := make(map[types.Object]ast.Expr)
	bounds := make(map[types.Object]ast.Expr)
	for at, stmt := range stmts {
		// A computed bound is staged once for both limits of the full view.
		if bound, exp := generatedValue(stmt); bound != nil && at+1 < len(stmts) && c.uses[c.object(bound)] == 2 && c.effectFree(exp) {
			if next, nextExp, _ := c.textViewCapture(stmts[at+1]); next != nil {
				if view, ok := ast.Unparen(nextExp).(*ast.SliceExpr); ok && view.Slice3 && sameExpr(c, view.High, bound) && sameExpr(c, view.Max, bound) {
					bounds[c.object(bound)] = exp
					values = append(values, bound)
					continue
				}
			}
		}
		id, exp, view := c.textViewCapture(stmt)
		if id == nil {
			id, exp = generatedValue(stmt)
			if id == nil {
				id, exp = c.textViewStringValue(stmt)
			}
			if id == nil || c.uses[c.object(id)] != 1 {
				break
			}
			if _, array := c.object(id).Type().Underlying().(*types.Array); array {
				break
			}
		}
		obj := c.object(id)
		values = append(values, id)
		initial[obj] = exp
		if view != nil {
			views[obj] = view
		}
	}
	if len(views) == 0 {
		return 0
	}
	// A later generated declaration can itself be the consuming statement.
	for count := len(values); count > 0; count-- {
		if count == len(stmts) {
			continue
		}
		result := statementExpression(stmts[count])
		var ordered []*ast.Ident
		for _, id := range values[:count] {
			if bounds[c.object(id)] == nil {
				ordered = append(ordered, id)
			}
		}
		if result == nil || !c.sameCaptureOrder(ordered, initial, views, result) {
			continue
		}
		if c.textViews == nil {
			c.textViews = make(map[types.Object]string)
		}
		for _, id := range values[:count] {
			obj := c.object(id)
			if bound := bounds[obj]; bound != nil {
				c.bindings[obj] = binding{name: c.exprAs(bound, obj.Type()), source: bound}
				continue
			}
			if view := views[obj]; view != nil {
				c.textViews[obj] = "TextView(" + c.expr(view) + ")"
			} else {
				c.bindings[obj] = binding{name: c.exprAs(initial[obj], obj.Type()), source: initial[obj]}
			}
		}
		return count
	}
	return 0
}
