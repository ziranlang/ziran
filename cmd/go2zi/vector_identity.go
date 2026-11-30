package main

import (
	"go/ast"
	"go/types"
)

// zi2go spells a pointer receiver as a plain dereference and reads it again
// at each use after staging the operation's values, on every target. That
// export shape names the receiver of exactly one checked operation, whether or
// not the pointer variable is reassigned.
func (c *converter) vectorPointerVariable(exp ast.Expr) bool {
	id := ident(exp)
	if id == nil {
		return false
	}
	obj, ok := c.object(id).(*types.Var)
	if !ok || obj.IsField() {
		return false
	}
	_, pointer := obj.Type().Underlying().(*types.Pointer)
	return pointer
}

// Vector operations recover direct places, pointer variable dereferences and
// fields selected through them. Pointer fields and computed pointers keep
// their exported staging.
func (c *converter) vectorPushOwner(exp ast.Expr) bool {
	if c.addressableVectorOwner(exp) {
		return true
	}
	switch e := ast.Unparen(exp).(type) {
	case *ast.StarExpr:
		return c.vectorPointerVariable(e.X)
	case *ast.SelectorExpr:
		// A field selected through a pointer variable is read like its
		// explicit dereference.
		selection := c.info.Selections[e]
		if selection == nil || selection.Kind() != types.FieldVal {
			return false
		}
		if !selection.Indirect() {
			return c.vectorPushOwner(e.X)
		}
		return len(selection.Index()) == 1 && c.vectorPointerVariable(e.X)
	}
	return false
}
