package main

import (
	"fmt"
	"go/ast"
	"go/types"
	"strings"
)

// Once is inline state, so copies made before first use stay independent.
func managedOnceType(t types.Type) bool {
	if t == nil {
		return false
	}
	n, ok := types.Unalias(t).(*types.Named)
	return ok && n.Obj().Pkg() != nil && n.Obj().Pkg().Path() == "sync" && n.Obj().Name() == "Once"
}

func managedOnceMethod(selection *types.Selection) bool {
	if selection == nil || selection.Obj().Name() != "Do" {
		return false
	}
	f, ok := selection.Obj().(*types.Func)
	if !ok {
		return false
	}
	sig := f.Type().(*types.Signature)
	if sig.Recv() == nil {
		return false
	}
	p, ok := sig.Recv().Type().(*types.Pointer)
	return ok && managedOnceType(p.Elem())
}

func (c *converter) managedOnceCall(call *ast.CallExpr) (string, bool) {
	if c.managed == nil || c.active.generated {
		return "", false
	}
	selector, _ := ast.Unparen(call.Fun).(*ast.SelectorExpr)
	var selection *types.Selection
	if selector != nil {
		selection = c.info.Selections[selector]
	}
	pkg, symbol := c.foreignSymbol(call.Fun)
	if !managedOnceMethod(selection) && !(pkg == "sync" && symbol == "OnceValue") {
		return "", false
	}
	if c.managed.frame == nil {
		return c.fail(call, "Go Once requires an owned single-threaded execution context"), true
	}
	c.active.stdlib["go_sync"] = true
	if selection == nil {
		return c.managedOnceValue(call), true
	}
	sig, ok := c.info.TypeOf(call.Fun).(*types.Signature)
	if !ok || sig.Variadic() || sig.Results().Len() != 0 || call.Ellipsis.IsValid() {
		return c.fail(call, "Go Once.Do requires its checked direct-call signature"), true
	}
	receiverType := selection.Obj().Type().(*types.Signature).Recv().Type()
	first := 0
	receiver := ""
	switch selection.Kind() {
	case types.MethodVal:
		receiver = c.managedRoot(c.selectedReceiver(c.expr(selector.X), selection, call), receiverType)
	case types.MethodExpr:
		if len(call.Args) == 0 || sig.Params().Len() != 2 || !types.Identical(sig.Params().At(0).Type(), receiverType) {
			return c.fail(call, "Go Once.Do method expression requires a checked receiver"), true
		}
		receiver = c.exprAs(call.Args[0], receiverType)
		first = 1
	default:
		return c.fail(call, "Go Once.Do requires a checked direct call"), true
	}
	if len(call.Args) != first+1 || sig.Params().Len() != first+1 {
		return c.fail(call, "Go Once.Do requires one checked callback"), true
	}
	callback := sig.Params().At(first).Type()
	fsig, ok := callback.Underlying().(*types.Signature)
	if !ok || fsig.Variadic() || fsig.Params().Len() != 0 || fsig.Results().Len() != 0 {
		return c.fail(call, "Go Once.Do requires checked func()"), true
	}
	helper := c.managedOnceDoHelper(callback, call)
	return helper + "(__go_execution," + receiver + "," + c.exprAs(call.Args[first], callback) + ")", true
}

func (c *converter) managedOnceValue(call *ast.CallExpr) string {
	sig, ok := c.info.TypeOf(call.Fun).(*types.Signature)
	if !ok || sig.Variadic() || sig.TypeParams().Len() != 0 || sig.Params().Len() != 1 || sig.Results().Len() != 1 || len(call.Args) != 1 || call.Ellipsis.IsValid() {
		return c.fail(call, "Go OnceValue requires its checked instantiated signature")
	}
	initType := sig.Params().At(0).Type()
	fsig, ok := initType.Underlying().(*types.Signature)
	resultSig, resultOK := sig.Results().At(0).Type().Underlying().(*types.Signature)
	if !ok || !resultOK || fsig.Variadic() || fsig.Params().Len() != 0 || fsig.Results().Len() != 1 || !types.Identical(fsig, resultSig) {
		return c.fail(call, "Go OnceValue requires checked func() T and func() T result")
	}
	valueType := fsig.Results().At(0).Type()
	// The existing managed function ABI cannot declare an inline array result
	// (including the zero-field struct representation). Diagnose here before
	// generating an invalid procedure type; do not change the cached value ABI.
	resultBase := valueType
	for {
		p, ok := resultBase.Underlying().(*types.Pointer)
		if !ok {
			break
		}
		resultBase = p.Elem()
	}
	if _, array := resultBase.Underlying().(*types.Array); array || nativeZeroStruct(resultBase) {
		return c.fail(call, "Go OnceValue array or zero-field result requires a checked managed function-result ABI")
	}
	functionType := c.typename(initType, call)
	valueName := c.typename(valueType, call)
	if c.err != nil {
		return ""
	}
	env := c.fresh("GoManagedOnceEnvironment_")
	create := c.fresh("GoManagedOnceValue_")
	invoke := c.fresh("GoManagedOnceInvoke_")
	layout := c.fresh("once_environment_layout_")
	roots := c.fresh("once_invoke_layout_")
	c.managed.frames = append(c.managed.frames, layout, roots)
	var b strings.Builder
	fmt.Fprintf(&b, "%s :: struct {once: GoOnce; initializer: %s; result: %s}\n", env, functionType, valueName)
	fmt.Fprintf(&b, "%s :: (execution: *GoManagedExecution,environment: *void) -> %s {\n if execution.%s < 0 {\n layout:=GoLayoutBegin(*execution.gc.registry,cast(s64)size_of(usize),cast(s64)size_of(usize))\n GoLayoutPointer(*execution.gc.registry,layout,0)\n if !GoLayoutEnd(*execution.gc.registry,layout) {GoFatalAbort(\"Go collector: invalid OnceValue roots\")}\n execution.%s=layout\n }\n frame:=GoFrameOpen(*execution.gc,execution.%s)\n defer GoFrameClose(*execution.gc,frame)\n GoFrameSet(*execution.gc,frame,0,environment)\n data:=cast(*%s)environment\n if GoOnceBegin(*execution.gc,*data.once) {\n previous_panic:=execution.gc.panicRepanicked\n execution.gc.panicRepanicked=previous_panic+1\n GoFuncCheck(*execution.gc,data.initializer)\n data.result=data.initializer.code(execution,data.initializer.env)\n execution.gc.panicRepanicked=previous_panic\n empty: %s\n data.initializer=empty\n GoOnceComplete(*data.once)\n }\n return data.result\n}\n", invoke, valueName, roots, roots, roots, env, functionType)
	fmt.Fprintf(&b, "%s :: (execution: *GoManagedExecution,frame: s64,slot: s64,initializer: %s) -> %s {\n if execution.%s < 0 {\n probe: %s\n base:=cast(*void)*probe\n layout:=GoLayoutBegin(*execution.gc.registry,cast(s64)size_of(%s),cast(s64)size_of(usize))\n GoLayoutPointer(*execution.gc.registry,layout,cast(s64)(cast(usize)*probe.initializer.env-cast(usize)base))\n", create, functionType, functionType, layout, env, env)
	c.managedLayoutFields(&b, valueType, "probe.result", "base")
	fmt.Fprintf(&b, " if !GoLayoutEnd(*execution.gc.registry,layout) {GoFatalAbort(\"Go collector: invalid OnceValue environment\")}\n execution.%s=layout\n }\n data:=cast(*%s)GoNew(*execution.gc,execution.%s)\n GoFrameSet(*execution.gc,frame,slot*cast(s64)size_of(usize),cast(*void)data)\n data.initializer=initializer\n result: %s = .{code=%s,env=cast(*void)data}\n return result\n}\n", layout, env, layout, functionType, invoke)
	c.active.externs = append(c.active.externs, b.String())
	return c.managedRoot(fmt.Sprintf("%s(__go_execution,__go_frame,%d,%s)", create, c.managedSlot(), c.exprAs(call.Args[0], initType)), sig.Results().At(0).Type())
}

func (c *converter) managedOnceDoHelper(callback types.Type, node ast.Node) string {
	c.active.stdlib["go_sync"] = true
	typ := c.typename(callback, node)
	helper := c.fresh("GoManagedOnceDo_")
	// Every invocation owns receiver and callback roots in its calling frame.
	c.active.externs = append(c.active.externs, fmt.Sprintf("%s :: (execution: *GoManagedExecution,once: *GoOnce,callback: %s) {\n if !GoOnceBegin(*execution.gc,once) {return}\n GoFuncCheck(*execution.gc,callback)\n callback.code(execution,callback.env)\n GoOnceComplete(once)\n}\n", helper, typ))
	return helper
}

func (c *converter) managedOnceMethodValue(e *ast.SelectorExpr, sel *types.Selection) string {
	if c.managed.frame == nil {
		return c.fail(e, "Go Once method value requires an owned execution context")
	}
	sig := sel.Type().(*types.Signature)
	valueType := c.managedFunctionType(sig, e)
	code, create := c.fresh("GoManagedOnceMethod_"), c.fresh("GoManagedOnceMethodValue_")
	callbackIndex := 0
	if sel.Kind() == types.MethodExpr {
		if len(sel.Index()) != 1 {
			return c.fail(e, "promoted Go Once method expression requires a checked receiver adapter")
		}
		callbackIndex = 1
	}
	callback := sig.Params().At(callbackIndex).Type()
	helper := c.managedOnceDoHelper(callback, e)
	callbackType := c.typename(callback, e)
	if sel.Kind() == types.MethodExpr {
		c.active.externs = append(c.active.externs, fmt.Sprintf("%s :: (execution: *GoManagedExecution,environment: *void,receiver: *GoOnce,callback: %s) {%s(execution,receiver,callback)}\n%s :: () -> %s {return .{code=%s,env=null}}\n", code, callbackType, helper, create, valueType, code))
		return create + "()"
	}
	receiverType := sel.Obj().Type().(*types.Signature).Recv().Type()
	receiver := c.managedRoot(c.selectedReceiver(c.expr(e.X), sel, e), receiverType)
	c.active.externs = append(c.active.externs, fmt.Sprintf("%s :: (execution: *GoManagedExecution,environment: *void,callback: %s) {%s(execution,cast(*GoOnce)environment,callback)}\n%s :: (execution: *GoManagedExecution,frame: s64,slot: s64,receiver: *GoOnce) -> %s {\n GoFrameSet(*execution.gc,frame,slot*cast(s64)size_of(usize),cast(*void)receiver)\n return .{code=%s,env=cast(*void)receiver}\n}\n", code, callbackType, helper, create, valueType, code))
	return c.managedRoot(fmt.Sprintf("%s(__go_execution,__go_frame,%d,%s)", create, c.managedSlot(), receiver), sig)
}
