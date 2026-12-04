package main

import (
	"fmt"
	"go/ast"
	"go/token"
	"go/types"
	"strings"
)

type managedFunctionType struct {
	typ      *types.Signature
	owner    *module
	name     string
	building bool
}

func (c *converter) managedFunctionType(sig *types.Signature, node ast.Node) string {
	if sig.Variadic() || sig.Results().Len() > 1 || sig.TypeParams().Len() != 0 {
		return c.fail(node, "managed function value needs checked variadic, multiple-result or generic invocation")
	}
	for _, f := range c.managed.functions {
		if types.Identical(f.typ, sig) {
			if f.building {
				return c.fail(node, "recursive Go function type %s is not supported", sig)
			}
			name := f.name
			if f.owner != c.active {
				if alias := c.importAlias(f.owner); alias != "" {
					name = alias + "." + name
				}
			}
			return "GoFunc(" + name + ")"
		}
	}
	// Reserve before following parameters/results so recursive function
	// signatures fail cleanly before any output is published.
	name := c.fresh("GoManagedInvoke_")
	index := len(c.managed.functions)
	c.managed.functions = append(c.managed.functions, managedFunctionType{typ: sig, owner: c.active, name: name, building: true})
	params := []string{"*GoManagedExecution", "*void"}
	for i := 0; i < sig.Params().Len(); i++ {
		params = append(params, c.typename(sig.Params().At(i).Type(), node))
	}
	result := "void"
	if sig.Results().Len() == 1 {
		result = c.typename(sig.Results().At(0).Type(), node)
	}
	c.managed.functions[index].building = false
	c.active.externs = append(c.active.externs, name+" :: #type ("+strings.Join(params, ", ")+") -> "+result+";")
	return "GoFunc(" + name + ")"
}

func (c *converter) managedCaptures(e *ast.FuncLit) []types.Object {
	var found []types.Object
	seen := make(map[types.Object]bool)
	ast.Inspect(e.Body, func(n ast.Node) bool {
		if id, ok := n.(*ast.Ident); ok {
			if obj, ok := c.info.Uses[id].(*types.Var); ok && !obj.IsField() && !c.packageObject(obj) && (obj.Pos() < e.Pos() || obj.Pos() > e.End()) && !seen[obj] {
				seen[obj] = true
				found = append(found, obj)
			}
		}
		return true
	})
	return found
}

func (c *converter) managedLiteral(e *ast.FuncLit) string {
	if c.managed == nil || c.active.generated {
		return c.fail(e, "function literals require managed invocation lowering")
	}
	sig := c.info.TypeOf(e).(*types.Signature)
	valueType := c.managedFunctionType(sig, e)
	if c.err != nil {
		return ""
	}
	if !c.managedNamedResultsCheck(sig, e.Body) {
		return ""
	}
	captures := c.managedCaptures(e)
	name := c.fresh("GoManagedLiteral_")
	envType := c.fresh("GoManagedEnvironment_")
	create := c.fresh("GoManagedClosure_")
	params := []string{"__go_execution: *GoManagedExecution", "__go_environment: *void"}
	for i := 0; i < sig.Params().Len(); i++ {
		obj := sig.Params().At(i)
		param := c.localName(obj)
		if param == "_" || param == "" {
			param = c.fresh("go_literal_arg_")
		}
		params = append(params, param+": "+c.typename(obj.Type(), e))
	}
	result := ""
	previousResult, previousFrame, previousPosition := c.resultType, c.managed.frame, c.position
	previousNamed := c.namedResults
	saved := make(map[types.Object]binding)
	defer func() {
		c.position = previousPosition
		c.resultType = previousResult
		c.namedResults = previousNamed
		c.managed.frame = previousFrame
		for obj, b := range saved {
			c.bindings[obj] = b
		}
	}()
	c.resultType = nil
	c.namedResults = nil
	if sig.Results().Len() == 1 {
		c.resultType = sig.Results().At(0).Type()
		result = " -> " + c.typename(c.resultType, e)
	}
	var environment strings.Builder
	createParams := []string{"execution: *GoManagedExecution", "frame: s64", "slot: s64"}
	createArgs := []string{"__go_execution", "__go_frame"}
	captureArgs := []string{}
	if len(captures) > 0 {
		fmt.Fprintf(&environment, "%s :: struct {\n", envType)
		for i, obj := range captures {
			field := fmt.Sprintf("capture_%d", i)
			typ := c.typename(obj.Type(), e)
			saved[obj] = c.bindings[obj]
			captureArgs = append(captureArgs, "*("+c.ref(obj)+")")
			c.bindings[obj] = binding{module: c.active, name: "((cast(*" + envType + ")__go_environment)." + field + ").*"}
			fmt.Fprintf(&environment, " %s: *%s\n", field, typ)
			createParams = append(createParams, field+": *"+typ)
		}
		environment.WriteString("}\n")
		c.active.externs = append(c.active.externs, environment.String())
	}
	frame := &managedFrame{name: c.fresh("literal_layout_"), bindings: make(map[types.Object]int), heap: c.managedFindHeap(e.Body)}
	c.managed.frame = frame
	c.managed.frames = append(c.managed.frames, frame.name)
	body := positionBuffer{at: &c.position}
	if len(captures) > 0 {
		fmt.Fprintf(&body, " GoFrameSet(*__go_execution.gc, __go_frame, %d * cast(s64)size_of(usize), __go_environment)\n", c.managedSlot())
	}
	for i := 0; i < sig.Params().Len(); i++ {
		c.managedBinding(sig.Params().At(i), &body)
	}
	for i := 0; i < sig.Params().Len(); i++ {
		obj := sig.Params().At(i)
		c.managedHeapBind(obj, c.ref(obj), &body, 1)
	}
	c.managedNamedResultsBegin(sig, e, &body)
	c.block(e.Body.List, &body, 1, nil)
	var b strings.Builder
	fmt.Fprintf(&b, "%s :: (%s)%s {\n if __go_execution.%s < 0 {\n layout := GoLayoutBegin(*__go_execution.gc.registry, %d * cast(s64)size_of(usize), cast(s64)size_of(usize))\n", name, strings.Join(params, ", "), result, frame.name, frame.slots)
	for i := 0; i < frame.slots; i++ {
		fmt.Fprintf(&b, " GoLayoutPointer(*__go_execution.gc.registry, layout, %d * cast(s64)size_of(usize))\n", i)
	}
	fmt.Fprintf(&b, " if !GoLayoutEnd(*__go_execution.gc.registry, layout) { GoFatalAbort(\"Go collector: invalid generated frame\") }\n __go_execution.%s=layout\n }\n __go_frame:=GoFrameOpen(*__go_execution.gc, __go_execution.%s)\n defer GoFrameClose(*__go_execution.gc, __go_frame)\n", frame.name, frame.name)
	positions := make([]token.Position, strings.Count(b.String(), "\n"))
	positions = append(positions, body.lines...)
	positions = append(positions, token.Position{})
	b.Write(body.Bytes())
	b.WriteString("}\n")
	text := b.String()
	c.active.externs = append(c.active.externs, text)
	if c.active.externLines == nil {
		c.active.externLines = make(map[string][]token.Position)
	}
	c.active.externLines[text] = positions
	b.Reset()
	fmt.Fprintf(&b, "%s :: (%s) -> %s {\n", create, strings.Join(createParams, ", "), valueType)
	if len(captures) > 0 {
		layout := c.fresh("closure_layout_")
		c.managed.frames = append(c.managed.frames, layout)
		fmt.Fprintf(&b, " if execution.%s < 0 {\n probe: %s\n layout:=GoLayoutBegin(*execution.gc.registry,cast(s64)size_of(%s),cast(s64)size_of(usize))\n", layout, envType, envType)
		for i := range captures {
			fmt.Fprintf(&b, " GoLayoutPointer(*execution.gc.registry,layout,cast(s64)(cast(usize)*probe.capture_%d-cast(usize)*probe))\n", i)
		}
		fmt.Fprintf(&b, " if !GoLayoutEnd(*execution.gc.registry,layout) { GoFatalAbort(\"Go collector: invalid generated closure\") }\n execution.%s=layout\n }\n data:=cast(*%s)GoNew(*execution.gc,execution.%s)\n GoFrameSet(*execution.gc,frame,slot*cast(s64)size_of(usize),cast(*void)data)\n", layout, envType, layout)
		for i := range captures {
			fmt.Fprintf(&b, " GoManagedCopy(cast(*void)*data.capture_%d,cast(*void)*capture_%d,cast(s64)size_of(*void))\n", i, i)
		}
		fmt.Fprintf(&b, " value: %s = .{code = %s, env = cast(*void)data}\n return value\n}\n", valueType, name)
	} else {
		fmt.Fprintf(&b, " value: %s = .{code = %s, env = null}\n return value\n}\n", valueType, name)
	}
	c.active.externs = append(c.active.externs, b.String())
	c.managed.frame = previousFrame
	createArgs = append(createArgs, fmt.Sprint(c.managedSlot()))
	createArgs = append(createArgs, captureArgs...)
	return c.managedRoot(create+"("+strings.Join(createArgs, ", ")+")", sig)
}

func (c *converter) managedInvokeValue(call *ast.CallExpr, value string, sig *types.Signature) string {
	typ := c.managedFunctionType(sig, call)
	if c.err != nil {
		return ""
	}
	helper := c.fresh("GoManagedCall_")
	params := []string{"execution: *GoManagedExecution", "value: " + typ}
	args := []string{"__go_execution", c.managedRoot(value, sig)}
	invoke := []string{"execution", "value.env"}
	for i, arg := range call.Args {
		if i >= sig.Params().Len() {
			return c.fail(call, "managed invocation needs checked tuple binding")
		}
		param := fmt.Sprintf("arg_%d", i)
		params = append(params, param+": "+c.typename(sig.Params().At(i).Type(), call))
		args = append(args, c.exprAs(arg, sig.Params().At(i).Type()))
		invoke = append(invoke, param)
	}
	result, prefix := "", ""
	if sig.Results().Len() == 1 {
		result = " -> " + c.typename(sig.Results().At(0).Type(), call)
		prefix = "return "
	}
	c.active.externs = append(c.active.externs, helper+" :: ("+strings.Join(params, ", ")+")"+result+" { GoFuncCheck(*execution.gc,value); "+prefix+"value.code("+strings.Join(invoke, ", ")+") }")
	return helper + "(" + strings.Join(args, ", ") + ")"
}

func (c *converter) managedNamedFunction(fn *types.Func, node ast.Node) string {
	sig := fn.Type().(*types.Signature)
	typ := c.managedFunctionType(sig, node)
	helper := c.fresh("GoManagedFunction_")
	create := c.fresh("GoManagedFunctionValue_")
	params := []string{"execution: *GoManagedExecution", "environment: *void"}
	args := []string{"execution"}
	for i := 0; i < sig.Params().Len(); i++ {
		name := fmt.Sprintf("arg_%d", i)
		params = append(params, name+": "+c.typename(sig.Params().At(i).Type(), node))
		args = append(args, name)
	}
	result, prefix := "", ""
	if sig.Results().Len() == 1 {
		result = " -> " + c.typename(sig.Results().At(0).Type(), node)
		prefix = "return "
	}
	c.active.externs = append(c.active.externs, helper+" :: ("+strings.Join(params, ", ")+")"+result+" { "+prefix+c.ref(fn)+"("+strings.Join(args, ", ")+") }", create+" :: () -> "+typ+" { value: "+typ+" = .{code = "+helper+", env = null}; return value }")
	return create + "()"
}

func (c *converter) managedMethodValue(e *ast.SelectorExpr, sel *types.Selection) string {
	if _, ok := sel.Recv().Underlying().(*types.Interface); ok {
		return c.managedInterfaceMethodValue(e, sel)
	}
	fn := sel.Obj().(*types.Func)
	if !c.localPackage(fn.Pkg()) {
		return c.fail(e, "external method value requires a checked native invocation adapter")
	}
	sig := sel.Type().(*types.Signature)
	typ := c.managedFunctionType(sig, e)
	if c.err != nil {
		return ""
	}
	recv := fn.Type().(*types.Signature).Recv().Type()
	recvType := c.typename(recv, e)
	code := c.fresh("GoManagedMethod_")
	create := c.fresh("GoManagedMethodValue_")
	params := []string{"execution: *GoManagedExecution", "environment: *void"}
	receiver := "(cast(*" + recvType + ")environment).*"
	_, pointer := recv.Underlying().(*types.Pointer)
	if pointer {
		receiver = "cast(" + recvType + ")environment"
	}
	args := []string{"execution", receiver}
	for i := 0; i < sig.Params().Len(); i++ {
		arg := fmt.Sprintf("arg_%d", i)
		params = append(params, arg+": "+c.typename(sig.Params().At(i).Type(), e))
		args = append(args, arg)
	}
	result, prefix := "", ""
	if sig.Results().Len() == 1 {
		result = " -> " + c.typename(sig.Results().At(0).Type(), e)
		prefix = "return "
	}
	c.active.externs = append(c.active.externs, code+" :: ("+strings.Join(params, ", ")+")"+result+" { "+prefix+c.ref(fn)+"("+strings.Join(args, ", ")+") }")
	var b strings.Builder
	fmt.Fprintf(&b, "%s :: (execution: *GoManagedExecution, frame: s64, slot: s64, receiver: %s) -> %s {\n", create, recvType, typ)
	if pointer {
		fmt.Fprintf(&b, " GoFrameSet(*execution.gc,frame,slot*cast(s64)size_of(usize),cast(*void)receiver)\n value: %s = .{code = %s, env = cast(*void)receiver}\n return value\n}\n", typ, code)
	} else {
		layout := c.fresh("method_layout_")
		c.managed.frames = append(c.managed.frames, layout)
		fmt.Fprintf(&b, " if execution.%s < 0 {\n probe: %s\n base:=cast(*void)*probe\n layout:=GoLayoutBegin(*execution.gc.registry,cast(s64)size_of(%s),cast(s64)size_of(usize))\n", layout, recvType, recvType)
		c.managedLayoutFields(&b, recv, "probe", "base")
		fmt.Fprintf(&b, " if !GoLayoutEnd(*execution.gc.registry,layout) { GoFatalAbort(\"Go collector: invalid generated method environment\") }\n execution.%s=layout\n }\n data:=GoNew(*execution.gc,execution.%s)\n GoFrameSet(*execution.gc,frame,slot*cast(s64)size_of(usize),data)\n GoManagedCopy(data,cast(*void)*receiver,cast(s64)size_of(%s))\n value: %s = .{code = %s, env = data}\n return value\n}\n", layout, layout, recvType, typ, code)
	}
	c.active.externs = append(c.active.externs, b.String())
	value := c.managedRoot(c.selectedReceiver(c.expr(e.X), sel, e), recv)
	return c.managedRoot(fmt.Sprintf("%s(__go_execution,__go_frame,%d,%s)", create, c.managedSlot(), value), sig)
}
