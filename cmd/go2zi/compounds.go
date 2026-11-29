package main

import (
	"go/ast"
	"go/token"
	"go/types"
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
	c.bindings[obj] = binding{name: c.exprAs(initial, obj.Type())}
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
	if !ok || !sameExpr(c, operation.X, left) || !sameExpr(c, operation.Y, right) {
		return "", 0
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
	if !types.Identical(typ, c.object(left).Type()) || !types.Identical(typ, c.object(right).Type()) {
		return "", 0
	}
	return c.expr(target) + " " + operation.Op.String() + "= " + c.exprAs(rhs, typ), start + 3
}
