package main

import (
	"go/ast"
	"go/token"
	"go/types"
)

// A fixed local/parameter pointer identity permits its pointee to remain mutable.
func (c *converter) stableVectorPointer(exp ast.Expr) bool {
	id := ident(exp)
	if id == nil {
		return false
	}
	obj, ok := c.object(id).(*types.Var)
	if !ok || obj.IsField() || obj.Parent() == nil {
		return false
	}
	if _, ok := obj.Type().Underlying().(*types.Pointer); !ok {
		return false
	}
	if obj.Pkg() != nil && obj.Parent() == obj.Pkg().Scope() {
		return false
	}
	if c.mutablePointers == nil {
		c.mutablePointers = make(map[types.Object]bool)
		mark := func(exp ast.Expr) {
			if id := ident(exp); id != nil {
				if variable, ok := c.object(id).(*types.Var); ok {
					if _, pointer := variable.Type().Underlying().(*types.Pointer); pointer {
						c.mutablePointers[variable] = true
					}
				}
			}
		}
		// Object identities handle shadowing and closure captures. Scan once:
		// checking each receiver against all files would be quadratic.
		for _, file := range c.files {
			ast.Inspect(file, func(node ast.Node) bool {
				switch n := node.(type) {
				case *ast.UnaryExpr:
					if n.Op == token.AND {
						mark(n.X)
					}
				case *ast.AssignStmt:
					for _, lhs := range n.Lhs {
						id := ident(lhs)
						if id != nil && (n.Tok != token.DEFINE || c.info.Defs[id] == nil) {
							mark(lhs)
						}
					}
				case *ast.RangeStmt:
					if n.Key != nil {
						mark(n.Key)
					}
					if n.Value != nil {
						mark(n.Value)
					}
				}
				return true
			})
		}
	}
	return !c.mutablePointers[obj]
}

// Push reads its receiver after staging the pushed value. A stable explicit
// pointer dereference preserves that order; mutable pointers and pointer fields
// need a separate receiver capture and are not admitted here.
func (c *converter) vectorPushOwner(exp ast.Expr) bool {
	if c.addressableVectorOwner(exp) {
		return true
	}
	pointer, ok := ast.Unparen(exp).(*ast.StarExpr)
	return ok && c.stableVectorPointer(pointer.X)
}
