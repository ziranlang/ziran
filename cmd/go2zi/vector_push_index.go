package main

import (
	"go/ast"
	"go/token"
	"go/types"
)

// The push value is staged before the first receiver read. An indexed receiver
// may panic, so admit it only when the value has no effect and cannot panic.
// Calls, pointer reads, division, shifts, and channel operations retain staging.
func (c *converter) vectorPushScalar(exp ast.Expr) bool {
	if c.info.Types[exp].Value != nil {
		return true
	}
	switch e := ast.Unparen(exp).(type) {
	case *ast.Ident:
		obj, ok := c.object(e).(*types.Var)
		if !ok || obj.IsField() || !token.IsIdentifier(c.bindings[obj].name) {
			return false
		}
		basic, ok := obj.Type().Underlying().(*types.Basic)
		return ok && basic.Info()&(types.IsNumeric|types.IsBoolean) != 0
	case *ast.UnaryExpr:
		return (e.Op == token.ADD || e.Op == token.SUB || e.Op == token.XOR || e.Op == token.NOT) && c.vectorPushScalar(e.X)
	case *ast.BinaryExpr:
		switch e.Op {
		case token.ADD, token.SUB, token.MUL, token.AND, token.OR, token.XOR, token.AND_NOT,
			token.EQL, token.NEQ, token.LSS, token.LEQ, token.GTR, token.GEQ, token.LAND, token.LOR:
			return c.vectorPushScalar(e.X) && c.vectorPushScalar(e.Y)
		}
	case *ast.CallExpr:
		if len(e.Args) != 1 || !c.info.Types[e.Fun].IsType() {
			return false
		}
		basic, ok := c.info.TypeOf(e).Underlying().(*types.Basic)
		return ok && basic.Info()&(types.IsNumeric|types.IsBoolean) != 0 && c.vectorPushScalar(e.Args[0])
	}
	return false
}

func (c *converter) vectorIndexedPushOwner(owner ast.Expr, value ast.Expr) bool {
	if !c.vectorPushScalar(value) {
		return false
	}
	indexed := false
	var place func(ast.Expr) bool
	place = func(exp ast.Expr) bool {
		switch e := ast.Unparen(exp).(type) {
		case *ast.Ident:
			return token.IsIdentifier(c.bindings[c.object(e)].name) && c.addressableVectorOwner(e)
		case *ast.SelectorExpr:
			selection := c.info.Selections[e]
			return selection != nil && selection.Kind() == types.FieldVal && !selection.Indirect() && place(e.X)
		case *ast.IndexExpr:
			if !c.vectorPushScalar(e.Index) {
				return false
			}
			if vector := c.vectorData(e.X); vector != nil {
				indexed = true
				return place(vector)
			}
			switch c.info.TypeOf(e.X).Underlying().(type) {
			case *types.Array, *types.Slice:
				indexed = true
				return place(e.X)
			}
		}
		return false
	}
	return place(owner) && indexed
}

// Native New accepts scalars and non-owning records of the active module, and
// its spelling must not resolve to a user procedure. Cross-module and opaque
// foreign types keep their existing Go binding.
func (c *converter) nativeNewAllocation(call *ast.CallExpr) bool {
	if len(call.Args) != 1 {
		return false
	}
	for _, binding := range c.bindings {
		if binding.name == "New" {
			return false
		}
	}
	allocated := c.info.TypeOf(call.Args[0])
	if c.containsOwned(allocated) {
		return false
	}
	switch allocated.Underlying().(type) {
	case *types.Struct:
		named, _ := types.Unalias(allocated).(*types.Named)
		return named != nil && c.localAllocation(named.Obj())
	case *types.Basic:
		basic := allocated.Underlying().(*types.Basic)
		if basic.Info()&(types.IsNumeric|types.IsBoolean|types.IsString) == 0 || basic.Kind() == types.Uintptr {
			return false
		}
		named, _ := types.Unalias(allocated).(*types.Named)
		return named == nil || c.localAllocation(named.Obj())
	}
	return false
}

// Native New spells a plain type name resolved in the active module, so named
// types from other Go packages or other reconstructed modules stay foreign.
func (c *converter) localAllocation(obj types.Object) bool {
	if obj == nil || obj.Pkg() != c.pkg {
		return false
	}
	binding, ok := c.bindings[obj]
	return ok && binding.module == c.active
}
