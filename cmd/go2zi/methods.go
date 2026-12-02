package main

import (
	"go/ast"
	"go/token"
	"go/types"
	"io"
	"strings"
)

func (c *converter) selectedPath(value string, typ types.Type, path []int, node ast.Node) (string, types.Type) {
	for _, index := range path {
		if pointer, ok := typ.Underlying().(*types.Pointer); ok {
			value = c.nativeCheckedPointer(value, typ, node)
			typ = pointer.Elem()
		}
		record, ok := typ.Underlying().(*types.Struct)
		if !ok || index < 0 || index >= record.NumFields() {
			return c.fail(node, "checked selection has no record field path"), typ
		}
		field := record.Field(index)
		if !c.localPackage(field.Pkg()) {
			return c.fail(node, "external field %s requires a typed #go_field binding", field.Name()), typ
		}
		value = "(" + value + ")." + c.field(field)
		typ = field.Type()
	}
	return value, typ
}

func (c *converter) selectedReceiver(value string, sel *types.Selection, node ast.Node) string {
	fn, ok := sel.Obj().(*types.Func)
	if !ok {
		return c.fail(node, "checked method selection has no function")
	}
	methodSet := types.NewMethodSet(sel.Recv())
	method := methodSet.Lookup(fn.Pkg(), fn.Name())
	if method == nil {
		if _, pointer := types.Unalias(sel.Recv()).(*types.Pointer); !pointer {
			method = types.NewMethodSet(types.NewPointer(sel.Recv())).Lookup(fn.Pkg(), fn.Name())
		}
	}
	if method == nil || method.Obj() != fn {
		return c.fail(node, "checked receiver method set does not contain %s", fn.Name())
	}
	path := sel.Index()
	value, actual := c.selectedPath(value, sel.Recv(), path[:len(path)-1], node)
	expected := fn.Type().(*types.Signature).Recv().Type()
	if types.Identical(actual, expected) {
		return value
	}
	if pointer, ok := types.Unalias(actual).(*types.Pointer); ok && types.Identical(pointer.Elem(), expected) {
		return "(" + c.nativeMethodPointer(value, actual, sel, node) + ").*"
	}
	if pointer, ok := types.Unalias(expected).(*types.Pointer); ok && types.Identical(actual, pointer.Elem()) {
		return "*(" + value + ")"
	}
	return c.fail(node, "checked method receiver adjustment from %s to %s is unavailable", actual, expected)
}

func (c *converter) selection(e *ast.SelectorExpr, sel *types.Selection) string {
	if c.managed != nil && !c.active.generated && managedOnceMethod(sel) {
		return c.managedOnceMethodValue(e, sel)
	}
	if c.managed != nil && !c.active.generated && sel.Kind() == types.MethodExpr {
		if _, ok := sel.Recv().Underlying().(*types.Interface); ok {
			return c.managedInterfaceMethodValue(e, sel)
		}
	}
	if sel.Kind() == types.FieldVal {
		value, _ := c.selectedPath(c.expr(e.X), sel.Recv(), sel.Index(), e)
		return value
	}
	if c.managed != nil && !c.active.generated && sel.Kind() == types.MethodVal {
		return c.managedMethodValue(e, sel)
	}
	if sel.Kind() == types.MethodExpr {
		fn := sel.Obj().(*types.Func)
		if !c.localPackage(fn.Pkg()) {
			return c.fail(e, "external method expression needs a checked native binding")
		}
		sig := sel.Type().(*types.Signature)
		if sig.Variadic() || sig.Results().Len() > 1 {
			return c.fail(e, "method expression has unsupported variadic or multiple results")
		}
		name := c.fresh("go_method_expression_")
		receiver := c.fresh("go_receiver_")
		params := []string{receiver + ": " + c.typename(sel.Recv(), e)}
		args := []string{c.selectedReceiver(receiver, sel, e)}
		if c.managed != nil {
			params = append([]string{"__go_execution: *GoManagedExecution", "__go_environment: *void"}, params...)
			args = append([]string{"__go_execution"}, args...)
		}
		for i := 1; i < sig.Params().Len(); i++ {
			param := c.fresh("go_argument_")
			params = append(params, param+": "+c.typename(sig.Params().At(i).Type(), e))
			args = append(args, param)
		}
		result, prefix := "", ""
		if sig.Results().Len() == 1 {
			result = " -> " + c.typename(sig.Results().At(0).Type(), e)
			prefix = "return "
		}
		c.active.externs = append(c.active.externs, name+" :: ("+strings.Join(params, ", ")+")"+result+" { "+prefix+c.ref(fn)+"("+strings.Join(args, ", ")+") }")
		if c.managed != nil {
			typ := c.managedFunctionType(sig, e)
			create := c.fresh("GoManagedMethodExpression_")
			c.active.externs = append(c.active.externs, create+" :: () -> "+typ+" { value: "+typ+" = .{code = "+name+", env = null};return value }")
			return create + "()"
		}
		return name
	}
	return c.fail(e, "bound method value requires receiver capture storage")
}

func (c *converter) methodCall(e *ast.SelectorExpr, sel *types.Selection, call *ast.CallExpr) string {
	if c.managed != nil && !c.active.generated {
		if _, ok := sel.Recv().Underlying().(*types.Interface); ok {
			return c.managedInterfaceCall(e, sel, call)
		}
	}
	fn := sel.Obj().(*types.Func)
	if !c.localPackage(fn.Pkg()) {
		return c.fail(call, "external method %s requires a typed native method binding", fn.Name())
	}
	sig := fn.Type().(*types.Signature)
	if sig.Results().Len() > 1 && (c.managed == nil || c.active.generated) {
		return c.fail(call, "method call has unsupported variadic or multiple results")
	}
	args := []string{c.selectedReceiver(c.expr(e.X), sel, e)}
	if c.managed != nil {
		args = append([]string{"__go_execution"}, args...)
	}
	if sig.Variadic() {
		args = append(args, c.variadicArguments(call, sig)...)
	} else {
		for i, arg := range call.Args {
			args = append(args, c.exprAs(arg, sig.Params().At(i).Type()))
		}
	}
	return c.ref(fn) + "(" + strings.Join(args, ", ") + ")"
}

type boundMethod struct {
	function *types.Func
	receiver string
}

func (c *converter) bindMethodValue(stmt *ast.AssignStmt, out io.Writer, depth int) bool {
	if c.managed != nil && !c.active.generated {
		return false
	}
	if stmt.Tok != token.DEFINE || len(stmt.Lhs) != 1 || len(stmt.Rhs) != 1 {
		return false
	}
	id := ident(stmt.Lhs[0])
	selector, ok := ast.Unparen(stmt.Rhs[0]).(*ast.SelectorExpr)
	if id == nil || id.Name == "_" || !ok {
		return false
	}
	sel := c.info.Selections[selector]
	if sel == nil || sel.Kind() != types.MethodVal {
		return false
	}
	fn := sel.Obj().(*types.Func)
	sig := fn.Type().(*types.Signature)
	if !c.localPackage(fn.Pkg()) || sig.Variadic() || sig.Results().Len() > 1 {
		c.fail(stmt, "bound method requires a checked local nonvariadic procedure")
		return true
	}
	obj := c.object(id)
	allowed := make(map[*ast.Ident]bool)
	for _, file := range c.files {
		ast.Inspect(file, func(node ast.Node) bool {
			if call, ok := node.(*ast.CallExpr); ok {
				if callee := ident(call.Fun); callee != nil && c.object(callee) == obj {
					allowed[callee] = true
				}
			}
			return true
		})
	}
	for use, target := range c.info.Uses {
		if target == obj && !allowed[use] {
			c.fail(use, "escaping or reassigned method values require a managed copyable closure")
			return true
		}
	}
	name := c.fresh("go_bound_receiver_")
	receiver := c.managedRoot(c.selectedReceiver(c.expr(selector.X), sel, selector), sig.Recv().Type())
	writeLine(out, depth, name+": "+c.typename(sig.Recv().Type(), selector)+" = "+receiver+";")
	if c.boundMethods == nil {
		c.boundMethods = make(map[types.Object]boundMethod)
	}
	c.boundMethods[obj] = boundMethod{fn, name}
	return true
}

func (c *converter) promotedMethods(obj types.Object, node ast.Node) {
	if c.active.generated || c.managed != nil || c.dependencyPaths[c.active.file] != "" {
		return
	}
	named, ok := obj.Type().(*types.Named)
	if !ok {
		return
	}
	if _, ok := named.Underlying().(*types.Struct); !ok {
		return
	}
	valueSet := types.NewMethodSet(named)
	for _, receiver := range []types.Type{named, types.NewPointer(named)} {
		methods := types.NewMethodSet(receiver)
		for i := 0; i < methods.Len(); i++ {
			sel := methods.At(i)
			if len(sel.Index()) < 2 {
				continue
			}
			fn := sel.Obj().(*types.Func)
			if receiver != named && valueSet.Lookup(fn.Pkg(), fn.Name()) != nil {
				continue
			}
			if !c.localPackage(fn.Pkg()) {
				c.fail(node, "promoted external method %s needs a checked native binding", fn.Name())
				return
			}
			sig := fn.Type().(*types.Signature)
			if sig.Variadic() || sig.Results().Len() > 1 {
				c.fail(node, "promoted method %s has unsupported variadic or multiple results", fn.Name())
				return
			}
			name := c.fresh("go_promoted_method_")
			recv := c.fresh("go_receiver_")
			params := []string{recv + ": " + c.typename(receiver, node)}
			args := []string{c.selectedReceiver(recv, sel, node)}
			for j := 0; j < sig.Params().Len(); j++ {
				arg := c.fresh("go_argument_")
				params = append(params, arg+": "+c.typename(sig.Params().At(j).Type(), node))
				args = append(args, arg)
			}
			result, prefix := "", ""
			if sig.Results().Len() == 1 {
				result = " -> " + c.typename(sig.Results().At(0).Type(), node)
				prefix = "return "
			}
			c.active.externs = append(c.active.externs, name+" :: ("+strings.Join(params, ", ")+")"+result+" #go_method "+quote(fn.Name())+" { "+prefix+c.ref(fn)+"("+strings.Join(args, ", ")+") }")
		}
	}
}
