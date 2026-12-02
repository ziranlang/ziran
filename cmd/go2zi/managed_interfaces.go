package main

import (
	"fmt"
	"go/ast"
	"go/types"
	"sort"
	"strings"
)

func managedMethodSet(t types.Type) []*types.Selection {
	set := types.NewMethodSet(t)
	result := make([]*types.Selection, set.Len())
	for i := range result {
		result[i] = set.At(i)
	}
	sort.Slice(result, func(i, j int) bool { return result[i].Obj().Id() < result[j].Obj().Id() })
	return result
}

// Parameter/result variable names are not part of a Go method signature.
func managedMethodSignature(sig *types.Signature) string {
	tuple := func(input *types.Tuple) *types.Tuple {
		values := make([]*types.Var, input.Len())
		for i := range values {
			v := input.At(i)
			values[i] = types.NewVar(v.Pos(), v.Pkg(), "", v.Type())
		}
		return types.NewTuple(values...)
	}
	canonical := types.NewSignatureType(nil, nil, nil, tuple(sig.Params()), tuple(sig.Results()), sig.Variadic())
	return types.TypeString(canonical, func(p *types.Package) string { return p.Path() })
}

func (c *converter) managedMethodABI(sig *types.Signature, node ast.Node) (string, []string, string) {
	if sig.Variadic() || (sig.Results().Len() > 1 && !c.managedJSONIO(sig)) || sig.TypeParams().Len() != 0 {
		return c.fail(node, "interface method needs checked variadic, multiple-result or generic invocation"), nil, ""
	}
	params := []string{"*GoContext", "*void"}
	for i := 0; i < sig.Params().Len(); i++ {
		if !c.active.generated && nativeSliceType(sig.Params().At(i).Type()) != nil {
			params = append(params, "GoSlice")
		} else {
			params = append(params, c.typename(sig.Params().At(i).Type(), node))
		}
	}
	result := "void"
	if c.managedJSONIO(sig) {
		c.active.stdlib["go_json_text"] = true
		result = "GoJsonIOResult"
	}
	if sig.Results().Len() == 1 {
		result = c.typename(sig.Results().At(0).Type(), node)
		if !c.active.generated && nativeSliceType(sig.Results().At(0).Type()) != nil {
			result = "GoSlice"
		}
	}
	alias := c.fresh("GoManagedMethodInvoke_")
	c.active.externs = append(c.active.externs, alias+" :: #type ("+strings.Join(params, ",")+") -> "+result+";")
	return alias, params, result
}

func (c *converter) managedFillMethods(b *strings.Builder, d managedType, node ast.Node) {
	for i, selection := range d.methods {
		fn := selection.Obj().(*types.Func)
		sig := fn.Type().(*types.Signature)
		fmt.Fprintf(b, " execution.%s_methods[%d]=.{name=%s,signature=%s}\n", d.name, i, quote(fn.Id()), quote(managedMethodSignature(sig)))
		if _, inter := d.typ.Underlying().(*types.Interface); inter {
			continue
		}
		if !c.localPackage(fn.Pkg()) {
			c.fail(node, "interface method %s needs a checked local implementation", fn.Name())
			return
		}
		if c.managed.json {
			switch fn.Name() {
			case "MarshalJSON", "MarshalText":
				c.fail(node, "native JSON v2: legacy %s methods require a checked native byte-slice/error adapter; use MarshalJSONTo for the supported codec boundary", fn.Name())
				return
			case "UnmarshalJSON", "UnmarshalText":
				c.fail(node, "native JSON v2: legacy %s methods require a checked native byte-slice adapter; use UnmarshalJSONFrom for the supported codec boundary", fn.Name())
				return
			}
		}
		alias, _, result := c.managedMethodABI(sig, node)
		if c.err != nil {
			return
		}
		thunk := c.fresh("GoManagedMethodThunk_")
		params := []string{"gc: *GoContext", "data: *void"}
		args := []string{"execution"}
		var body strings.Builder
		// The session deliberately embeds GoContext first, matching callbacks from
		// go_runtime_values/go_fmt. Other GoContext owners cannot invoke these thunks.
		fmt.Fprintf(&body, " execution:=cast(*GoManagedExecution)gc\n receiver: %s\n", c.typename(d.typ, node))
		if _, pointer := d.typ.Underlying().(*types.Pointer); pointer {
			fmt.Fprintf(&body, " receiver=cast(%s)data\n", c.typename(d.typ, node))
		} else {
			fmt.Fprintf(&body, " GoManagedCopy(cast(*void)*receiver,data,cast(s64)size_of(%s))\n", c.typename(d.typ, node))
		}
		c.managedReceiverChecks(&body, selection, "receiver", node)
		args = append(args, strings.ReplaceAll(c.selectedReceiver("receiver", selection, node), "__go_execution", "execution"))
		for j := 0; j < sig.Params().Len(); j++ {
			arg := fmt.Sprintf("arg_%d", j)
			if slice := nativeSliceType(sig.Params().At(j).Type()); !c.active.generated && slice != nil {
				params = append(params, arg+": GoSlice")
				args = append(args, nativeSliceResult(arg, c.typename(slice.Elem(), node)))
			} else {
				params = append(params, arg+": "+c.typename(sig.Params().At(j).Type(), node))
				args = append(args, arg)
			}
		}
		prefix := ""
		suffix := ""
		if result != "void" {
			prefix = "return "
			suffix = " -> " + result
		}
		if c.managedJSONIO(sig) {
			fmt.Fprintf(&body, " values:=%s(%s)\n result: GoJsonIOResult=.{count=values.value_0,error=values.value_1}\n return result\n", c.ref(fn), strings.Join(args, ","))
		} else if sig.Results().Len() == 1 && !c.active.generated && nativeSliceType(sig.Results().At(0).Type()) != nil {
			fmt.Fprintf(&body, " value:=%s(%s)\n return %s\n", c.ref(fn), strings.Join(args, ","), nativeSliceRaw("value"))
		} else {
			fmt.Fprintf(&body, " %s%s(%s)\n", prefix, c.ref(fn), strings.Join(args, ","))
		}
		c.active.externs = append(c.active.externs, thunk+" :: ("+strings.Join(params, ",")+")"+suffix+" {\n"+body.String()+"}\n")
		fmt.Fprintf(b, " (cast(*%s)*execution.%s_methods[%d].code).* = %s\n", alias, d.name, i, thunk)
	}
	if len(d.methods) > 0 {
		fmt.Fprintf(b, " execution.%s.methods=execution.%s_methods[:]\n", d.name, d.name)
	}
}

func (c *converter) managedReceiverChecks(b *strings.Builder, selection *types.Selection, value string, node ast.Node) {
	actual := selection.Recv()
	path := selection.Index()
	for _, index := range path[:len(path)-1] {
		if pointer, ok := actual.Underlying().(*types.Pointer); ok {
			fmt.Fprintf(b, " if %s == null {GoPanicNil(gc)}\n", value)
			actual = pointer.Elem()
		}
		record, ok := actual.Underlying().(*types.Struct)
		if !ok {
			c.fail(node, "interface receiver has no checked promoted field path")
			return
		}
		field := record.Field(index)
		value = "(" + value + ")." + c.field(field)
		actual = field.Type()
	}
	expected := selection.Obj().Type().(*types.Signature).Recv().Type()
	if pointer, ok := actual.Underlying().(*types.Pointer); ok && types.Identical(pointer.Elem(), expected) {
		if len(path) == 1 {
			fmt.Fprintf(b, " if %s == null {%s}\n", value, c.nativeValueMethodPanic(selection, node, "gc"))
		} else {
			fmt.Fprintf(b, " if %s == null {GoPanicNil(gc)}\n", value)
		}
	}
}

func (c *converter) managedInterfaceType(t types.Type, node ast.Node) string {
	d := managedType{typ: t, name: fmt.Sprintf("type_%d", len(c.managed.types)), base: "GoIface", kind: "Interface", equal: "Iface", hash: "Iface", owner: c.active, init: c.fresh("GoManagedDescribe_"), lazy: true, methods: managedMethodSet(t)}
	c.managed.types = append(c.managed.types, d)
	var b strings.Builder
	fmt.Fprintf(&b, "%s :: (execution: *GoManagedExecution) -> *GoType {\n if execution.%s_state != 0 {return *execution.%s}\n execution.%s_state=1\n descriptor:=*execution.%s\n descriptor.key=%s\n descriptor.name=%s\n descriptor.kind=.Interface\n descriptor.size=cast(s64)size_of(GoIface)\n descriptor.layout=GoLayoutAny(*execution.gc)\n descriptor.equal=GoEqualIface\n descriptor.hash=GoHashIface\n", d.init, d.name, d.name, d.name, d.name, quote(types.TypeString(t, func(p *types.Package) string { return p.Path() })), quote(types.TypeString(t, func(p *types.Package) string { return p.Name() })))
	c.managedFillMethods(&b, d, node)
	fmt.Fprintf(&b, " GoTypeRegister(*execution.gc,descriptor)\n execution.%s_state=2\n return descriptor\n}\n", d.name)
	c.active.externs = append(c.active.externs, b.String())
	return d.name
}

func (c *converter) managedInterfaceConversion(text string, expected types.Type, node ast.Node) string {
	desc := c.managedType(expected, node)
	helper := c.fresh("GoManagedToInterface_")
	c.active.externs = append(c.active.externs, helper+" :: (execution: *GoManagedExecution, value: GoAny) -> GoIface {return GoIfaceConvert(*execution.gc,"+c.managedDescriptor(desc, "execution")+",value)}")
	return c.managedRoot(helper+"(__go_execution,"+text+")", expected)
}

func (c *converter) managedInterfaceInvoker(selection *types.Selection, node ast.Node) (string, *types.Signature) {
	inter := selection.Recv().Underlying().(*types.Interface)
	fn := selection.Obj().(*types.Func)
	sig := fn.Type().(*types.Signature)
	methods := managedMethodSet(inter)
	index := -1
	for i, m := range methods {
		if m.Obj().Id() == fn.Id() {
			index = i
			break
		}
	}
	if index < 0 {
		return c.fail(node, "interface method is absent from its checked method set"), sig
	}
	alias, _, result := c.managedMethodABI(sig, node)
	if c.err != nil {
		return "", sig
	}
	helper := c.fresh("GoManagedInterfaceCall_")
	params := []string{"execution: *GoManagedExecution", "value: GoIface"}
	args := []string{"*execution.gc", "value.data"}
	for i := 0; i < sig.Params().Len(); i++ {
		name := fmt.Sprintf("arg_%d", i)
		params = append(params, name+": "+c.typename(sig.Params().At(i).Type(), node))
		if !c.active.generated && nativeSliceType(sig.Params().At(i).Type()) != nil {
			args = append(args, nativeSliceRaw(name))
		} else {
			args = append(args, name)
		}
	}
	suffix, prefix := "", ""
	if result != "void" {
		suffix = " -> " + result
		prefix = "return "
	}
	invoke := prefix + "code(" + strings.Join(args, ",") + ")"
	if sig.Results().Len() == 1 && !c.active.generated {
		if slice := nativeSliceType(sig.Results().At(0).Type()); slice != nil {
			suffix = " -> " + c.typename(sig.Results().At(0).Type(), node)
			invoke = "result:=code(" + strings.Join(args, ",") + ")\n return " + nativeSliceResult("result", c.typename(slice.Elem(), node))
		}
	}
	if c.managedJSONIO(sig) {
		packet := c.typename(sig.Results(), node)
		suffix = " -> " + packet
		invoke = "values:=code(" + strings.Join(args, ",") + ")\n result: " + packet + "=.{value_0=values.count,value_1=values.error}\n return result"
	}
	body := fmt.Sprintf("%s :: (%s)%s {\n tab:=GoIfaceTab(*execution.gc,value)\n code:=(cast(*%s)(cast(usize)tab+cast(usize)size_of(GoItab)+%d*cast(usize)size_of(GoMethodCode))).*\n %s\n}\n", helper, strings.Join(params, ","), suffix, alias, index, invoke)
	c.active.externs = append(c.active.externs, body)
	return helper, sig
}

func (c *converter) managedInterfaceCall(e *ast.SelectorExpr, selection *types.Selection, call *ast.CallExpr) string {
	helper, sig := c.managedInterfaceInvoker(selection, call)
	if c.err != nil {
		return ""
	}
	invoke := []string{"__go_execution", c.managedRoot(c.exprAs(e.X, selection.Recv()), selection.Recv())}
	for i, arg := range call.Args {
		invoke = append(invoke, c.exprAs(arg, sig.Params().At(i).Type()))
	}
	text := helper + "(" + strings.Join(invoke, ",") + ")"
	if sig.Results().Len() == 1 {
		text = c.managedRoot(text, sig.Results().At(0).Type())
	}
	return text
}

func (c *converter) managedInterfaceMethodValue(e *ast.SelectorExpr, selection *types.Selection) string {
	invoke, sig := c.managedInterfaceInvoker(selection, e)
	valueSig := selection.Type().(*types.Signature)
	typ := c.managedFunctionType(valueSig, e)
	if c.err != nil {
		return ""
	}
	methodExpr := selection.Kind() == types.MethodExpr
	code, create := c.fresh("GoManagedInterfaceMethod_"), c.fresh("GoManagedInterfaceValue_")
	params := []string{"execution: *GoManagedExecution", "environment: *void"}
	args := []string{"execution"}
	var body strings.Builder
	if !methodExpr {
		fmt.Fprintln(&body, " receiver: GoIface\n GoManagedCopy(cast(*void)*receiver,environment,cast(s64)size_of(GoIface))")
		args = append(args, "receiver")
	}
	for i := 0; i < valueSig.Params().Len(); i++ {
		name := fmt.Sprintf("arg_%d", i)
		params = append(params, name+": "+c.typename(valueSig.Params().At(i).Type(), e))
		args = append(args, name)
	}
	suffix, prefix := "", ""
	if sig.Results().Len() == 1 {
		suffix = " -> " + c.typename(sig.Results().At(0).Type(), e)
		prefix = "return "
	}
	fmt.Fprintf(&body, " %s%s(%s)\n", prefix, invoke, strings.Join(args, ","))
	c.active.externs = append(c.active.externs, code+" :: ("+strings.Join(params, ",")+")"+suffix+" {\n"+body.String()+"}\n")
	if methodExpr {
		c.active.externs = append(c.active.externs, create+" :: () -> "+typ+" {value: "+typ+"=.{code="+code+",env=null};return value}")
		return create + "()"
	}
	declaration := fmt.Sprintf("%s :: (execution: *GoManagedExecution,frame:s64,slot:s64,receiver:GoIface) -> %s {\n unused GoIfaceTab(*execution.gc,receiver)\n data:=GoNew(*execution.gc,GoLayoutAny(*execution.gc))\n GoFrameSet(*execution.gc,frame,slot*cast(s64)size_of(usize),data)\n GoManagedCopy(data,cast(*void)*receiver,cast(s64)size_of(GoIface))\n value: %s=.{code=%s,env=data}\n return value\n}\n", create, typ, typ, code)
	c.active.externs = append(c.active.externs, declaration)
	receiver := c.managedRoot(c.exprAs(e.X, selection.Recv()), selection.Recv())
	return c.managedRoot(fmt.Sprintf("%s(__go_execution,__go_frame,%d,%s)", create, c.managedSlot(), receiver), valueSig)
}
