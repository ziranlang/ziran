package main

import (
	"fmt"
	"go/ast"
	"go/token"
	"go/types"
	"strings"
)

// Match the complete allocation closure. Recovery, integer/element-size bounds,
// growth, copying, and commit must all agree before reconstructing an operation.
func (c *converter) vectorReserveTemporary(stmts []ast.Stmt) int {
	if len(c.vectors) == 0 || len(stmts) < 4 {
		return 0
	}
	requested, initial := generatedValue(stmts[0])
	if requested == nil || c.object(requested).Type() != types.Typ[types.Int64] {
		return 0
	}
	resultAt := 1
	var maximum *ast.Ident
	var maximumInitial ast.Expr
	if id, exp := generatedValue(stmts[1]); id != nil && c.object(id).Type() == types.Typ[types.Int64] {
		maximum, maximumInitial = id, exp
		resultAt++
		// An effectful maximum is captured before its typed operation argument.
		// Consume both only when the capture is used solely by that argument.
		if len(stmts) > 2 && c.uses[c.object(id)] == 1 {
			if _, call := ast.Unparen(exp).(*ast.CallExpr); call {
				if bound, value := generatedValue(stmts[2]); bound != nil && sameExpr(c, value, id) && c.object(bound).Type() == types.Typ[types.Int64] {
					maximum = bound
					resultAt++
				}
			}
		}
	}
	if len(stmts) < resultAt+3 {
		return 0
	}
	result, zero := generatedValue(stmts[resultAt])
	if result == nil || ident(zero) == nil || c.object(ident(zero)) != types.Universe.Lookup("false") || c.object(result).Type() != types.Typ[types.Bool] {
		return 0
	}
	assignment, ok := stmts[resultAt+1].(*ast.AssignStmt)
	if !ok || assignment.Tok != token.ASSIGN || len(assignment.Lhs) != 1 || len(assignment.Rhs) != 1 || !sameExpr(c, assignment.Lhs[0], result) {
		return 0
	}
	call, ok := ast.Unparen(assignment.Rhs[0]).(*ast.CallExpr)
	if !ok || len(call.Args) != 0 || call.Ellipsis.IsValid() {
		return 0
	}
	closure, ok := ast.Unparen(call.Fun).(*ast.FuncLit)
	if !ok {
		return 0
	}
	growthAt := 2
	if maximum != nil {
		growthAt++
	}
	if len(closure.Body.List) < growthAt+2 {
		return 0
	}
	growth, ok := closure.Body.List[growthAt].(*ast.IfStmt)
	if !ok || len(growth.Body.List) != 4 {
		return 0
	}
	condition, ok := ast.Unparen(growth.Cond).(*ast.BinaryExpr)
	if !ok || condition.Op != token.GTR || !sameExpr(c, condition.X, requested) {
		return 0
	}
	capacityField, ok := ast.Unparen(condition.Y).(*ast.SelectorExpr)
	if !ok || capacityField.Sel.Name != "Capacity" || !c.vectorType(c.info.TypeOf(capacityField.X)) {
		return 0
	}
	owner := capacityField.X
	stable, _ := c.vectorIndexedOwnerPlace(owner)
	if !c.vectorPushOwner(owner) && !stable {
		return 0
	}
	vector := c.vectors[types.Unalias(c.info.TypeOf(owner)).(*types.Named).Obj()]
	declaration, ok := growth.Body.List[0].(*ast.DeclStmt)
	if !ok {
		return 0
	}
	group, ok := declaration.Decl.(*ast.GenDecl)
	if !ok || group.Tok != token.VAR || len(group.Specs) != 1 {
		return 0
	}
	item, ok := group.Specs[0].(*ast.ValueSpec)
	if !ok || len(item.Names) != 1 || len(item.Values) != 0 || !types.Identical(c.object(item.Names[0]).Type(), vector.elem) {
		return 0
	}
	inner, ok := growth.Body.List[3].(*ast.IfStmt)
	grownAt := 3
	if maximum != nil {
		grownAt++
	}
	if !ok || len(inner.Body.List) != grownAt+4 {
		return 0
	}
	capacity, ok := inner.Body.List[0].(*ast.AssignStmt)
	if !ok || len(capacity.Lhs) != 1 || ident(capacity.Lhs[0]) == nil {
		return 0
	}
	grown, ok := inner.Body.List[grownAt].(*ast.AssignStmt)
	if !ok || len(grown.Lhs) != 1 || ident(grown.Lhs[0]) == nil {
		return 0
	}
	v, n, r := sourceNode(c.fset, owner), requested.Name, result.Name
	z, k, g, t := item.Names[0].Name, ident(capacity.Lhs[0]).Name, ident(grown.Lhs[0]).Name, sourceNode(c.fset, item.Type)
	boundedGuard, boundedCapacity := "", ""
	if maximum != nil {
		m := maximum.Name
		boundedGuard = fmt.Sprintf("if %s < 0 || %s > %s || %s.Capacity > %s { return false }\n", m, n, m, v, m)
		boundedCapacity = fmt.Sprintf("if %s > %s { %s = %s }\n", k, m, k, m)
	}
	// Resize drops removed owned elements before zeroing them, extends with
	// zero values, and commits the count only after successful allocation.
	resize := len(closure.Body.List) == growthAt+7
	tail := ""
	operation := "VecReserve"
	if resize {
		shrink, ok := closure.Body.List[growthAt+2].(*ast.IfStmt)
		if !ok || len(shrink.Body.List) != 1 {
			return 0
		}
		loop, ok := shrink.Body.List[0].(*ast.ForStmt)
		if !ok {
			return 0
		}
		start, ok := loop.Init.(*ast.AssignStmt)
		if !ok || len(start.Lhs) != 1 || ident(start.Lhs[0]) == nil {
			return 0
		}
		i := ident(start.Lhs[0]).Name
		drop := ""
		if c.containsOwned(vector.elem) {
			body := loop.Body.List
			if len(body) < 2 {
				return 0
			}
			store, ok := body[len(body)-1].(*ast.AssignStmt)
			if !ok || len(store.Lhs) != 1 || c.ownedSequence(vector.elem, store.Lhs[0], body[:len(body)-1], false) != len(body)-1 {
				return 0
			}
			var text strings.Builder
			for _, statement := range body[:len(body)-1] {
				text.WriteString(sourceNode(c.fset, statement))
				text.WriteByte('\n')
			}
			drop = text.String()
		}
		tail = fmt.Sprintf(`var %[4]s %[5]s
if %[2]s < %[1]s.Count {
 for %[3]s := %[2]s; %[3]s < %[1]s.Count; %[3]s++ { %[6]s%[1]s.Data[%[3]s] = %[4]s }
}
%[1]s.Data = %[1]s.Data[:%[2]s]
for %[3]s := %[1]s.Count; %[3]s < %[2]s; %[3]s++ { %[1]s.Data[%[3]s] = %[4]s }
%[1]s.Count = %[2]s
`, v, n, i, z, t, drop)
		operation = "VecResize"
		if maximum != nil {
			operation = "VecResizeBounded"
		}
	} else if len(closure.Body.List) != growthAt+2 || maximum != nil {
		return 0
	}
	template := fmt.Sprintf(`%[3]s = func() (ok bool) {
 defer func() { if recover() != nil { ok = false } }()
 if %[2]s < 0 { return false }
 %[8]sif %[2]s > %[1]s.Capacity {
  var %[4]s %[7]s
  if uint64(%[2]s) > uint64(^uint(0) >> 1) { return false }
  if unsafe.Sizeof(%[4]s) != 0 && uint64(%[2]s) > uint64(^uint(0) >> 1)/uint64(unsafe.Sizeof(%[4]s)) { return false }
  if %[2]s > %[1]s.Capacity {
   %[5]s := %[1]s.Capacity
   if %[5]s < 1 { %[5]s = 8 }
   for %[5]s < %[2]s {
    if %[5]s > 4611686018427387903 { %[5]s = %[2]s; break }
    %[5]s *= 2
   }
   %[9]s%[6]s := make([]%[7]s, %[1]s.Count, %[5]s)
   copy(%[6]s, %[1]s.Data[:%[1]s.Count])
   %[1]s.Data = %[6]s
   %[1]s.Capacity = %[5]s
  }
 }
 %[10]sreturn true
}()`, v, n, r, z, k, g, t, boundedGuard, boundedCapacity, tail)
	if !c.vectorTemplate(stmts[resultAt+1:resultAt+2], template) {
		return 0
	}
	valid := true
	ast.Inspect(assignment, func(node ast.Node) bool {
		if id, ok := node.(*ast.Ident); ok && (id.Name == "uint" || id.Name == "uint64") && c.object(id) != types.Universe.Lookup(id.Name) {
			valid = false
		}
		if call, ok := node.(*ast.CallExpr); ok {
			if selector, ok := call.Fun.(*ast.SelectorExpr); ok && selector.Sel.Name == "Sizeof" {
				pkg, name := c.symbol(selector)
				valid = valid && pkg == "unsafe" && name == "Sizeof"
			}
		}
		return valid
	})
	consumed := resultAt + 2
	if !valid || c.uses[c.object(requested)] != c.objectReads(c.object(requested), stmts[resultAt+1:consumed]) || c.uses[c.object(result)] != 2 || !c.firstStatementRead(c.object(result), stmts[consumed]) {
		return 0
	}
	if maximum != nil && c.uses[c.object(maximum)] != c.objectReads(c.object(maximum), stmts[resultAt+1:consumed]) {
		return 0
	}
	args := c.expr(owner) + ", " + c.exprAs(initial, types.Typ[types.Int64])
	if maximum != nil {
		args += ", " + c.exprAs(maximumInitial, types.Typ[types.Int64])
	}
	c.bindings[c.object(result)] = binding{name: operation + "(" + args + ")"}
	return consumed
}
