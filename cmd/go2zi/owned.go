package main

import (
	"go/ast"
	"go/token"
	"go/types"
	"strings"
)

// Ownership is recovered from checked Vec identities and recursively owned
// fields. Raw pointers, borrowed slices and maps do not acquire ownership.
func (c *converter) containsOwned(t types.Type) bool {
	return c.containsOwnedType(t, make(map[types.Type]bool))
}
func (c *converter) containsOwnedType(t types.Type, seen map[types.Type]bool) bool {
	if t == nil || seen[t] {
		return false
	}
	if c.vectorType(t) {
		return true
	}
	seen[t] = true
	switch t := t.Underlying().(type) {
	case *types.Array:
		return t.Len() != 0 && c.containsOwnedType(t.Elem(), seen)
	case *types.Struct:
		for i := 0; i < t.NumFields(); i++ {
			if c.containsOwnedType(t.Field(i).Type(), seen) {
				return true
			}
		}
	}
	return false
}

func (c *converter) ownedPlace(stmts []ast.Stmt) ast.Expr {
	if len(stmts) == 0 {
		return nil
	}
	if owner := c.vectorDrop(stmts); owner != nil {
		return owner
	}
	if loop, ok := stmts[0].(*ast.ForStmt); ok {
		if condition, ok := loop.Cond.(*ast.BinaryExpr); ok && condition.Op == token.LSS {
			if count, ok := ast.Unparen(condition.Y).(*ast.SelectorExpr); ok && count.Sel.Name == "Count" && c.vectorType(c.info.TypeOf(count.X)) {
				return count.X
			}
			if call, ok := ast.Unparen(condition.Y).(*ast.CallExpr); ok && len(call.Args) == 1 && ident(call.Fun) != nil && c.object(ident(call.Fun)) == types.Universe.Lookup("len") {
				if _, ok := c.info.TypeOf(call.Args[0]).Underlying().(*types.Array); ok {
					return call.Args[0]
				}
			}
		}
	}
	if assign, ok := stmts[0].(*ast.AssignStmt); ok && len(assign.Lhs) == 1 {
		return c.vectorData(assign.Lhs[0])
	}
	return nil
}

func placeParent(e ast.Expr) ast.Expr {
	switch e := ast.Unparen(e).(type) {
	case *ast.SelectorExpr:
		return e.X
	case *ast.IndexExpr:
		return e.X
	}
	return nil
}
func storageRoot(e ast.Expr) ast.Expr {
	for e != nil {
		if parent := placeParent(e); parent != nil {
			e = parent
		} else {
			return ast.Unparen(e)
		}
	}
	return nil
}
func (c *converter) ownedMember(stmts []ast.Stmt, owner ast.Expr, field *types.Var) ast.Expr {
	for place := c.ownedPlace(stmts); place != nil; place = placeParent(place) {
		if selection, ok := ast.Unparen(place).(*ast.SelectorExpr); ok && c.object(selection.Sel) == field && sameExpr(c, selection.X, owner) {
			return place
		}
	}
	return nil
}
func (c *converter) objectReads(obj types.Object, nodes []ast.Stmt) int {
	count := 0
	for _, node := range nodes {
		ast.Inspect(node, func(n ast.Node) bool {
			if id, ok := n.(*ast.Ident); ok && c.info.Uses[id] == obj {
				count++
			}
			return true
		})
	}
	return count
}

// Validate the entire recursive drop/clear, including loop bounds, cursor
// identities, field order and every reset. A move clears without dropping the
// transferred children; a drop visits children before resetting their owner.
// Every value follows the exact DropOwnedValue/ClearOwnedValue traversal:
// vectors, non-empty fixed arrays (empty loop bodies for content-free
// elements) and every record field, whether or not it owns anything.
func (c *converter) ownedSequence(t types.Type, owner ast.Expr, stmts []ast.Stmt, moving bool) int {
	if !c.containsOwned(t) || len(stmts) == 0 {
		return 0
	}
	return c.ownedShape(t, owner, stmts, moving)
}

// ownedShape matches the recursive drop/clear statement shape for a value of
// any vector, array or record type. Only the record-field recursion descends
// into non-owned members; every other caller already proved owned content.
func (c *converter) ownedShape(t types.Type, owner ast.Expr, stmts []ast.Stmt, moving bool) int {
	if len(stmts) == 0 {
		return 0
	}
	if c.vectorType(t) {
		start := 0
		if !moving {
			start = c.ownedElements(t, owner, stmts)
			if start < 0 {
				return 0
			}
		}
		if drop := c.vectorDrop(stmts[start:]); drop != nil && sameExpr(c, drop, owner) {
			return start + 3
		}
		return 0
	}
	switch t := t.Underlying().(type) {
	case *types.Array:
		if t.Len() == 0 {
			return 0
		}
		return c.ownedLoop(t.Elem(), owner, stmts, moving, false)
	case *types.Struct:
		consumed := 0
		for i := 0; i < t.NumFields(); i++ {
			field := t.Field(i)
			if !c.emitsDropShape(field.Type()) {
				continue
			}
			place := c.ownedMember(stmts[consumed:], owner, field)
			if place == nil {
				return 0
			}
			n := c.ownedShape(field.Type(), place, stmts[consumed:], moving)
			if n == 0 {
				return 0
			}
			consumed += n
		}
		return consumed
	}
	return 0
}

// emitsDropShape reports whether DropOwnedValue renders any statement for a
// value of this type: vectors, non-empty fixed arrays, and records holding
// either, recursively. Scalars, empty arrays and all-scalar records render
// nothing, so the emitter skips them entirely.
func (c *converter) emitsDropShape(t types.Type) bool {
	return c.emitsDropShapeType(t, make(map[types.Type]bool))
}

func (c *converter) emitsDropShapeType(t types.Type, seen map[types.Type]bool) bool {
	if t == nil || seen[t] {
		return false
	}
	if c.vectorType(t) {
		return true
	}
	switch u := t.Underlying().(type) {
	case *types.Array:
		return u.Len() != 0
	case *types.Struct:
		seen[t] = true
		seen[u] = true
		for i := 0; i < u.NumFields(); i++ {
			if c.emitsDropShapeType(u.Field(i).Type(), seen) {
				return true
			}
		}
	}
	return false
}
func (c *converter) ownedElements(t types.Type, owner ast.Expr, stmts []ast.Stmt) int {
	named, ok := types.Unalias(t).(*types.Named)
	if !ok {
		return -1
	}
	vector, ok := c.vectors[named.Obj()]
	if !ok {
		return -1
	}
	if !c.containsOwned(vector.elem) {
		return 0
	}
	if n := c.ownedLoop(vector.elem, owner, stmts, false, true); n != 0 {
		return n
	}
	return -1
}
func (c *converter) ownedLoop(elem types.Type, owner ast.Expr, stmts []ast.Stmt, moving, vector bool) int {
	if len(stmts) == 0 {
		return 0
	}
	loop, ok := stmts[0].(*ast.ForStmt)
	if !ok {
		return 0
	}
	init, ok := loop.Init.(*ast.AssignStmt)
	if !ok || init.Tok != token.DEFINE || len(init.Lhs) != 1 || len(init.Rhs) != 1 {
		return 0
	}
	cursor := ident(init.Lhs[0])
	if cursor == nil || !strings.HasPrefix(cursor.Name, "value_") {
		return 0
	}
	if vector {
		call, ok := init.Rhs[0].(*ast.CallExpr)
		if !ok || len(call.Args) != 1 || ident(call.Fun) == nil || c.object(ident(call.Fun)) != types.Universe.Lookup("int64") {
			return 0
		}
		if n, ok := intValue(c, call.Args[0]); !ok || n != 0 {
			return 0
		}
	} else if n, ok := intValue(c, init.Rhs[0]); !ok || n != 0 {
		return 0
	}
	condition, ok := loop.Cond.(*ast.BinaryExpr)
	if !ok || condition.Op != token.LSS || !sameExpr(c, condition.X, cursor) || !c.rangeStep(loop.Post, cursor) {
		return 0
	}
	if vector {
		count, ok := ast.Unparen(condition.Y).(*ast.SelectorExpr)
		if !ok || count.Sel.Name != "Count" || !sameExpr(c, count.X, owner) {
			return 0
		}
	} else {
		call, ok := ast.Unparen(condition.Y).(*ast.CallExpr)
		if !ok || len(call.Args) != 1 || ident(call.Fun) == nil || c.object(ident(call.Fun)) != types.Universe.Lookup("len") || !sameExpr(c, call.Args[0], owner) {
			return 0
		}
	}
	if len(loop.Body.List) == 0 {
		// A destructor loop over elements without owned content renders
		// empty; the cursor must still belong to this loop alone.
		if vector || c.containsOwned(elem) {
			return 0
		}
		obj := c.object(cursor)
		if c.uses[obj] != c.objectReads(obj, stmts[:1]) {
			return 0
		}
		return 1
	}
	var item ast.Expr
	for place := c.ownedPlace(loop.Body.List); place != nil; place = placeParent(place) {
		access, ok := ast.Unparen(place).(*ast.IndexExpr)
		if !ok || !sameExpr(c, access.Index, cursor) {
			continue
		}
		base := access.X
		if vector {
			base = c.vectorData(base)
		}
		if base != nil && sameExpr(c, base, owner) {
			item = place
			break
		}
	}
	if item == nil || !types.Identical(c.info.TypeOf(item), elem) || c.ownedShape(elem, item, loop.Body.List, moving) != len(loop.Body.List) {
		return 0
	}
	obj := c.object(cursor)
	if c.uses[obj] != c.objectReads(obj, stmts[:1]) {
		return 0
	}
	return 1
}

func (c *converter) ownedMoveTemporary(stmts []ast.Stmt) int {
	if len(stmts) < 5 {
		return 0
	}
	capture, source := generatedValue(stmts[0])
	if capture == nil || !c.containsOwned(c.object(capture).Type()) || c.uses[c.object(capture)] != 1 || !c.addressableVectorOwner(source) {
		return 0
	}
	if !types.Identical(c.object(capture).Type(), c.info.TypeOf(source)) {
		return 0
	}
	n := c.ownedSequence(c.object(capture).Type(), source, stmts[1:], true)
	if n == 0 || len(stmts) <= n+1 {
		return 0
	}
	next := stmts[n+1]
	if !c.firstStatementRead(c.object(capture), next) && !c.constantArgumentRead(c.object(capture), next) {
		return 0
	}
	c.bindings[c.object(capture)] = binding{name: c.exprAs(source, c.object(capture).Type())}
	return n + 1
}

func (c *converter) ownedDiscard(stmts []ast.Stmt) (string, int) {
	if len(stmts) < 5 {
		return "", 0
	}
	first, initial := generatedValue(stmts[0])
	second, source := generatedValue(stmts[1])
	if first == nil || second == nil || !sameExpr(c, source, first) || !c.containsOwned(c.object(first).Type()) || !types.Identical(c.object(first).Type(), c.object(second).Type()) || c.uses[c.object(first)] != 1 {
		return "", 0
	}
	if _, call := ast.Unparen(initial).(*ast.CallExpr); !call {
		return "", 0
	}
	n := c.ownedSequence(c.object(second).Type(), second, stmts[2:], false)
	if n == 0 || c.uses[c.object(second)] != c.objectReads(c.object(second), stmts[2:2+n]) {
		return "", 0
	}
	return c.expr(initial), n + 2
}

func (c *converter) vectorOperation(stmts []ast.Stmt) (string, int) {
	owner := c.ownedPlace(stmts)
	if owner == nil || !c.vectorType(c.info.TypeOf(owner)) {
		return "", 0
	}
	stable, _ := c.vectorIndexedOwnerPlace(owner)
	if !c.vectorPushOwner(owner) && !stable {
		return "", 0
	}
	n := c.ownedElements(c.info.TypeOf(owner), owner, stmts)
	if n < 0 {
		return "", 0
	}
	if drop := c.vectorDrop(stmts[n:]); drop != nil && sameExpr(c, drop, owner) {
		return "VecFree(" + c.expr(owner) + ")", n + 3
	}
	if len(stmts) < n+2 {
		return "", 0
	}
	first, ok := stmts[n].(*ast.AssignStmt)
	if !ok || first.Tok != token.ASSIGN || len(first.Lhs) != 1 || len(first.Rhs) != 1 || !sameExpr(c, c.vectorData(first.Lhs[0]), owner) {
		return "", 0
	}
	view, ok := ast.Unparen(first.Rhs[0]).(*ast.SliceExpr)
	if !ok || view.Slice3 || view.Low != nil || !sameExpr(c, c.vectorData(view.X), owner) {
		return "", 0
	}
	if zero, ok := intValue(c, view.High); !ok || zero != 0 {
		return "", 0
	}
	second, ok := stmts[n+1].(*ast.AssignStmt)
	if !ok || second.Tok != token.ASSIGN || len(second.Lhs) != 1 || len(second.Rhs) != 1 {
		return "", 0
	}
	count, ok := ast.Unparen(second.Lhs[0]).(*ast.SelectorExpr)
	if !ok || count.Sel.Name != "Count" || !sameExpr(c, count.X, owner) {
		return "", 0
	}
	if zero, ok := intValue(c, second.Rhs[0]); !ok || zero != 0 {
		return "", 0
	}
	return "VecClear(" + c.expr(owner) + ")", n + 2
}

func (c *converter) vectorSwap(stmts []ast.Stmt) (string, int) {
	if len(stmts) < 3 {
		return "", 0
	}
	capture, left := generatedValue(stmts[0])
	if capture == nil || !c.vectorType(c.object(capture).Type()) || c.uses[c.object(capture)] != 1 || !c.vectorSwapOwner(left) {
		return "", 0
	}
	a, ok := stmts[1].(*ast.AssignStmt)
	if !ok || a.Tok != token.ASSIGN || len(a.Lhs) != 1 || len(a.Rhs) != 1 || !sameExpr(c, a.Lhs[0], left) {
		return "", 0
	}
	right := a.Rhs[0]
	b, ok := stmts[2].(*ast.AssignStmt)
	if !ok || b.Tok != token.ASSIGN || len(b.Lhs) != 1 || len(b.Rhs) != 1 || !sameExpr(c, b.Lhs[0], right) || !sameExpr(c, b.Rhs[0], capture) || !c.vectorSwapOwner(right) || !types.Identical(c.info.TypeOf(right), c.object(capture).Type()) {
		return "", 0
	}
	return "VecSwap(" + c.expr(left) + ", " + c.expr(right) + ")", 3
}

func (c *converter) vectorSwapOwner(exp ast.Expr) bool {
	if c.vectorPushOwner(exp) {
		return true
	}
	switch e := ast.Unparen(exp).(type) {
	case *ast.SelectorExpr:
		selection := c.info.Selections[e]
		return selection != nil && selection.Kind() == types.FieldVal && !selection.Indirect() && c.vectorSwapOwner(e.X)
	case *ast.IndexExpr:
		if !c.effectFree(e.Index) {
			return false
		}
		if owner := c.vectorData(e.X); owner != nil {
			return c.vectorPushOwner(owner)
		}
		_, array := c.info.TypeOf(e.X).Underlying().(*types.Array)
		return array && c.vectorPushOwner(e.X)
	}
	return false
}

// Recover a complete captured destination, owned RHS, move-clear, drop and store.
func (c *converter) ownedAssignment(stmts []ast.Stmt) (string, int) {
	if len(stmts) < 3 {
		return "", 0
	}
	start := 0
	var pointer *ast.Ident
	var target ast.Expr
	if def, ok := stmts[0].(*ast.AssignStmt); ok && def.Tok == token.DEFINE && len(def.Lhs) == 1 && len(def.Rhs) == 1 {
		address, ok := ast.Unparen(def.Rhs[0]).(*ast.UnaryExpr)
		pointer = ident(def.Lhs[0])
		if pointer == nil || !strings.HasPrefix(pointer.Name, "value_") || !ok || address.Op != token.AND {
			return "", 0
		}
		target, start = address.X, 1
	}
	value, initial := generatedValue(stmts[start])
	if value == nil || c.uses[c.object(value)] != 1 {
		return "", 0
	}
	typ := c.object(value).Type()
	if !c.containsOwned(typ) || !types.Identical(typ, c.info.TypeOf(initial)) {
		return "", 0
	}
	if target != nil && !types.Identical(c.info.TypeOf(target), typ) {
		return "", 0
	}
	start++
	moved := c.ownedSequence(typ, initial, stmts[start:], true)
	if moved != 0 {
		if !c.addressableVectorOwner(initial) {
			return "", 0
		}
		start += moved
	} else {
		// A source place must have its exact move-clear. Calls and zero values
		// construct fresh owners and have no move-clear to recover.
		call, fresh := ast.Unparen(initial).(*ast.CallExpr)
		if fresh {
			fresh = !c.info.Types[call.Fun].IsType()
		}
		if !fresh && !c.zeroValue(initial, typ) {
			return "", 0
		}
	}
	for start < len(stmts) {
		next, source := generatedValue(stmts[start])
		if next == nil {
			break
		}
		if !sameExpr(c, source, value) || !types.Identical(c.object(next).Type(), typ) || c.uses[c.object(next)] != 1 {
			return "", 0
		}
		value = next
		start++
	}
	for end := start; end < len(stmts); end++ {
		store, ok := stmts[end].(*ast.AssignStmt)
		if !ok || store.Tok != token.ASSIGN || len(store.Lhs) != 1 || len(store.Rhs) != 1 || !sameExpr(c, store.Rhs[0], value) {
			continue
		}
		if !types.Identical(c.info.TypeOf(store.Lhs[0]), typ) {
			return "", 0
		}
		if pointer == nil {
			// EmitDestination skips the address capture only for an identifier.
			if ident(store.Lhs[0]) == nil {
				return "", 0
			}
			target = store.Lhs[0]
		} else {
			place, ok := ast.Unparen(store.Lhs[0]).(*ast.StarExpr)
			if !ok || !sameExpr(c, place.X, pointer) {
				return "", 0
			}
			// The captured address must be private to this drop and store. In
			// particular, reject an RHS read or any escaped/additional use.
			if c.uses[c.object(pointer)] != c.objectReads(c.object(pointer), stmts[start:end+1]) {
				return "", 0
			}
		}
		if end == start || c.ownedSequence(typ, store.Lhs[0], stmts[start:end], false) != end-start {
			return "", 0
		}
		return c.expr(target) + " = " + c.exprAs(initial, typ), end + 1
	}
	return "", 0
}
