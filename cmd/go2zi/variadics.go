package main

import (
	"go/ast"
	"go/types"
	"strings"
)

func (c *converter) nilVariadic(typ types.Type, node ast.Node) string {
	name := c.fresh("go_variadic_nil_")
	value := c.fresh("go_variadic_empty_")
	c.active.externs = append(c.active.externs, name+" :: () -> "+c.typename(typ, node)+" { "+value+": "+c.typename(typ, node)+"; return "+value+"; }")
	return name + "()"
}

func (c *converter) variadicCall(call *ast.CallExpr, fn *types.Func) string {
	sig := fn.Type().(*types.Signature)
	if c.bindings[fn].module == nil || sig.TypeParams().Len() != 0 || (sig.Results().Len() > 1 && (c.managed == nil || c.active.generated)) {
		return c.fail(call, "variadic call requires a checked local concrete procedure")
	}
	args := c.variadicArguments(call, sig)
	if c.managed != nil {
		args = append([]string{"__go_execution"}, args...)
	}
	return c.ref(fn) + "(" + strings.Join(args, ", ") + ")"
}

func (c *converter) variadicArguments(call *ast.CallExpr, sig *types.Signature) []string {
	fixed := sig.Params().Len() - 1
	slice := sig.Params().At(fixed).Type()
	element := slice.(*types.Slice).Elem()
	if _, ok := element.Underlying().(*types.Interface); ok && c.managed == nil {
		c.fail(call, "interface variadic arguments require managed interface values")
		return nil
	}
	var args []string
	for i := 0; i < fixed; i++ {
		args = append(args, c.exprAs(call.Args[i], sig.Params().At(i).Type()))
	}
	if call.Ellipsis.IsValid() {
		last := call.Args[fixed]
		if id := ident(last); id != nil && c.object(id) == types.Universe.Lookup("nil") {
			args = append(args, c.nilVariadic(slice, call))
		} else {
			args = append(args, c.exprAs(last, slice))
		}
	} else if len(call.Args) == fixed {
		args = append(args, c.nilVariadic(slice, call))
	} else {
		args = append(args, c.managedPack(call, slice, call.Args[fixed:]))
	}
	return args
}
