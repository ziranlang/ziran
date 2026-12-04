package main

import (
	"go/ast"
	"go/token"
	"go/types"
	"maps"
	"strings"
)

// Zi stages an effectful index before capturing a mutation destination. Keep
// that entire sequence together, including the RHS and old-value captures.
func (c *converter) indexedMutation(stmts []ast.Stmt) (string, int) {
	if len(stmts) < 4 {
		return "", 0
	}
	index, initial := generatedValue(stmts[0])
	if index == nil || c.uses[c.object(index)] != 1 {
		return "", 0
	}
	def, ok := stmts[1].(*ast.AssignStmt)
	if !ok || def.Tok != token.DEFINE || len(def.Rhs) != 1 {
		return "", 0
	}
	address, ok := ast.Unparen(def.Rhs[0]).(*ast.UnaryExpr)
	if !ok || address.Op != token.AND {
		return "", 0
	}
	destination, ok := ast.Unparen(address.X).(*ast.IndexExpr)
	if !ok || !sameExpr(c, destination.Index, index) {
		return "", 0
	}
	obj := c.object(index)
	previous, bound := c.bindings[obj]
	c.bindings[obj] = binding{name: c.exprAs(initial, obj.Type()), source: initial}
	defer func() {
		if bound {
			c.bindings[obj] = previous
		} else {
			delete(c.bindings, obj)
		}
	}()
	if text, count := c.compoundTemporary(stmts[1:]); count > 0 {
		return text, count + 1
	}
	if text, ok := c.stagedMutation(stmts[1], stmts[2], stmts[3]); ok {
		return text, 4
	}
	return "", 0
}

// compoundTemporary restores the exporter's old-value and RHS captures as one
// checked compound assignment. A computed destination must retain its address
// capture before either operand is evaluated.
func (c *converter) compoundTemporary(stmts []ast.Stmt) (string, int) {
	if len(stmts) < 3 {
		return "", 0
	}
	start := 0
	var addressID *ast.Ident
	var target ast.Expr
	if def, ok := stmts[0].(*ast.AssignStmt); ok && def.Tok == token.DEFINE && len(def.Lhs) == 1 && len(def.Rhs) == 1 {
		id := ident(def.Lhs[0])
		address, ok := ast.Unparen(def.Rhs[0]).(*ast.UnaryExpr)
		if id == nil || !strings.HasPrefix(id.Name, "value_") || c.uses[c.object(id)] != 2 || !ok || address.Op != token.AND {
			return "", 0
		}
		addressID, target, start = id, address.X, 1
	}
	if len(stmts) < start+3 {
		return "", 0
	}
	left, old := generatedValue(stmts[start])
	right, rhs := generatedValue(stmts[start+1])
	if left == nil || right == nil || c.uses[c.object(left)] != 1 || c.uses[c.object(right)] != 1 {
		return "", 0
	}
	store, ok := stmts[start+2].(*ast.AssignStmt)
	if !ok || store.Tok != token.ASSIGN || len(store.Lhs) != 1 || len(store.Rhs) != 1 {
		return "", 0
	}
	operation, ok := ast.Unparen(store.Rhs[0]).(*ast.BinaryExpr)
	if !ok || !sameExpr(c, operation.X, left) {
		return "", 0
	}
	rightType := c.object(right).Type()
	indirect := false
	if !sameExpr(c, operation.Y, right) {
		read, ok := ast.Unparen(operation.Y).(*ast.StarExpr)
		pointer, pointerOK := rightType.Underlying().(*types.Pointer)
		if !ok || !pointerOK || !sameExpr(c, read.X, right) {
			return "", 0
		}
		rightType, indirect = pointer.Elem(), true
	}
	switch operation.Op {
	case token.ADD, token.SUB, token.MUL, token.QUO, token.REM:
	default:
		return "", 0
	}
	if addressID == nil {
		// Reading an identifier and storing it again uses the same location even
		// when the RHS mutates it. More complex locations require the capture.
		id := ident(old)
		if id == nil || !sameExpr(c, store.Lhs[0], id) {
			return "", 0
		}
		target = id
	} else {
		read, readOK := ast.Unparen(old).(*ast.StarExpr)
		write, writeOK := ast.Unparen(store.Lhs[0]).(*ast.StarExpr)
		if !readOK || !writeOK || !sameExpr(c, read.X, addressID) || !sameExpr(c, write.X, addressID) {
			return "", 0
		}
	}
	typ := c.info.TypeOf(target)
	if !types.Identical(typ, c.object(left).Type()) || !types.Identical(typ, rightType) {
		return "", 0
	}
	value := c.exprAs(rhs, c.object(right).Type())
	if indirect {
		value = "(" + value + ").*"
	}
	return c.expr(target) + " " + operation.Op.String() + "= " + value, start + 3
}

// Keep a captured destination and its complete aggregate construction together.
// Leaving the address as a source local would make unrelated member calls see
// an escaped parent, changing the exporter's staging decisions.
func (c *converter) destinationTemporary(stmts []ast.Stmt) (string, int) {
	if len(stmts) < 4 {
		return "", 0
	}
	def, ok := stmts[0].(*ast.AssignStmt)
	if !ok || def.Tok != token.DEFINE || len(def.Lhs) != 1 || len(def.Rhs) != 1 {
		return "", 0
	}
	pointer := ident(def.Lhs[0])
	address, ok := ast.Unparen(def.Rhs[0]).(*ast.UnaryExpr)
	if pointer == nil || !strings.HasPrefix(pointer.Name, "value_") || c.uses[c.object(pointer)] != 1 || !ok || address.Op != token.AND {
		return "", 0
	}
	saved := maps.Clone(c.bindings)
	matched := false
	defer func() {
		if !matched {
			c.bindings = saved
		}
	}()
	// A synthetic identifier destination is used only to validate the RHS's
	// first read. The real captured store is validated again by mutation.
	readContext := func(stmt ast.Stmt) *ast.AssignStmt {
		store, ok := stmt.(*ast.AssignStmt)
		if !ok || store.Tok != token.ASSIGN || len(store.Lhs) != 1 || len(store.Rhs) != 1 {
			return nil
		}
		lhs, ok := ast.Unparen(store.Lhs[0]).(*ast.StarExpr)
		if !ok || !sameExpr(c, lhs.X, pointer) {
			return nil
		}
		return &ast.AssignStmt{Lhs: []ast.Expr{pointer}, Tok: token.ASSIGN, Rhs: store.Rhs}
	}
	count := 0
	if context := readContext(stmts[3]); context != nil && c.conditionalTemporary(stmts[1], stmts[2], context) {
		count = 4
	} else {
		// arrayTemporary needs the following store to consume its fresh array.
		// Its use count and every ordered element assignment remain mandatory.
		for i := 3; i < len(stmts); i++ {
			if context := readContext(stmts[i]); context != nil {
				sequence := append([]ast.Stmt(nil), stmts[1:i]...)
				sequence = append(sequence, context)
				if _, consumed := c.arrayTemporary(sequence); consumed == i-1 {
					count = i + 1
				}
				break
			}
		}
	}
	if count == 0 {
		return "", 0
	}
	text, ok := c.mutation(stmts[0], stmts[count-1])
	if !ok {
		return "", 0
	}
	matched = true
	return text, count
}
