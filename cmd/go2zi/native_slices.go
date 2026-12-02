package main

import (
	"fmt"
	"go/ast"
	"go/types"
	"strings"
)

func nativeSliceType(t types.Type) *types.Slice {
	if t == nil {
		return nil
	}
	s, _ := t.Underlying().(*types.Slice)
	return s
}
func nativeSliceRaw(value string) string {
	return ".{data=cast(*void)(" + value + ").data,count=cast(s64)(" + value + ").count,capacity=cast(s64)(" + value + ").capacity}"
}
func nativeSliceResult(value, element string) string {
	return ".{data=cast(*" + element + ")" + value + ".data,count=cast(isize)" + value + ".count,capacity=cast(isize)" + value + ".capacity}"
}
func (c *converter) nativeSliceView(value string, typ types.Type, node ast.Node) string {
	slice := nativeSliceType(typ)
	if slice == nil {
		return c.fail(node, "native slice view requires a checked slice")
	}
	helper := c.fresh("GoNativeView_")
	c.active.externs = append(c.active.externs, helper+" :: (value: "+c.typename(typ, node)+") -> []"+c.typename(slice.Elem(), node)+" { return value.data[: cast(s64)value.count] }\n")
	return helper + "(" + value + ")"
}
func (c *converter) nativeSliceIndex(e *ast.IndexExpr) string {
	return c.nativeSliceIndexValue(c.exprAs(e.X, c.info.TypeOf(e.X)), c.expr(e.Index), c.info.TypeOf(e.X), c.info.TypeOf(e.Index), e)
}
func (c *converter) nativeSliceIndexValue(value, index string, typ, indexType types.Type, node ast.Node) string {
	element := c.typename(nativeSliceType(typ).Elem(), node)
	signed := true
	if b, ok := types.Default(indexType).Underlying().(*types.Basic); ok {
		signed = b.Info()&types.IsUnsigned == 0
	}
	helper := c.fresh("GoNativeIndex_")
	c.active.externs = append(c.active.externs, fmt.Sprintf("%s :: (execution: *GoManagedExecution,value: %s,index: %s) -> *%s {\n if index < 0 || cast(u64)index >= cast(u64)value.count { GoPanicBounds(*execution.gc,0,cast(u64)index,%t,cast(s64)value.count); return null }\n return *value.data[cast(isize)index]\n}\n", helper, c.typename(typ, node), c.typename(types.Default(indexType), node), element, signed))
	return "(" + helper + "(__go_execution," + value + "," + index + ")).*"
}
func (c *converter) nativeSliceExpression(e *ast.SliceExpr) (string, bool) {
	sourceType := c.info.TypeOf(e.X)
	sourceSlice := nativeSliceType(sourceType)
	array, arr := sourceType.Underlying().(*types.Array)
	pointer, ptr := sourceType.Underlying().(*types.Pointer)
	if ptr {
		array, arr = pointer.Elem().Underlying().(*types.Array)
	}
	if sourceSlice == nil && !arr {
		return "", false
	}
	resultType := c.info.TypeOf(e)
	resultSlice := nativeSliceType(resultType)
	element := c.typename(resultSlice.Elem(), e)
	helper := c.fresh("GoNativeReslice_")
	params := []string{"execution: *GoManagedExecution"}
	args := []string{"__go_execution"}
	var body strings.Builder
	if sourceSlice != nil {
		params = append(params, "source: "+c.typename(sourceType, e))
		args = append(args, c.exprAs(e.X, sourceType))
	} else {
		if ptr {
			params = append(params, "array: "+c.typename(sourceType, e))
			args = append(args, c.exprAs(e.X, sourceType))
		} else {
			params = append(params, "array: *"+c.typename(sourceType, e))
			args = append(args, c.managedRoot("*("+c.expr(e.X)+")", types.NewPointer(sourceType)))
		}
		fmt.Fprintf(&body, " source: %s = .{data=cast(*%s)array,count=%d,capacity=%d}\n", c.typename(resultType, e), element, array.Len(), array.Len())
		body.WriteString(" if array == null {GoPanicNil(*execution.gc)}\n")
	}
	bounds := []string{"0", "cast(s64)source.count", "cast(s64)source.capacity"}
	signedBounds := []bool{true, true, true}
	for i, exp := range []ast.Expr{e.Low, e.High, e.Max} {
		if exp == nil {
			continue
		}
		name := fmt.Sprintf("bound_%d", i)
		params = append(params, name+": s64")
		args = append(args, "cast(s64)("+c.expr(exp)+")")
		bounds[i] = name
		if b, ok := types.Default(c.info.TypeOf(exp)).Underlying().(*types.Basic); ok {
			signedBounds[i] = b.Info()&types.IsUnsigned == 0
		}
	}
	fmt.Fprintf(&body, " low: s64=%s\n high: s64=%s\n maximum: s64=%s\n", bounds[0], bounds[1], bounds[2])
	code := 2
	if arr {
		code = 1
	}
	if e.Slice3 {
		fmt.Fprintf(&body, " if maximum < 0 || maximum > cast(s64)source.capacity {GoPanicBounds(*execution.gc,%d,cast(u64)maximum,%t,cast(s64)source.capacity);return .{}}\n", code+3, signedBounds[2])
		fmt.Fprintf(&body, " if high < 0 || high > maximum {GoPanicBounds(*execution.gc,6,cast(u64)high,%t,maximum);return .{}}\n", signedBounds[1])
		fmt.Fprintf(&body, " if low < 0 || low > high {GoPanicBounds(*execution.gc,7,cast(u64)low,%t,high);return .{}}\n", signedBounds[0])
	} else {
		fmt.Fprintf(&body, " if high < 0 || high > cast(s64)source.capacity {GoPanicBounds(*execution.gc,%d,cast(u64)high,%t,cast(s64)source.capacity);return .{}}\n", code, signedBounds[1])
		fmt.Fprintf(&body, " if low < 0 || low > high {GoPanicBounds(*execution.gc,3,cast(u64)low,%t,high);return .{}}\n", signedBounds[0])
	}

	fmt.Fprintf(&body, " result: %s=.{data=source.data,count=cast(isize)(high-low),capacity=cast(isize)(maximum-low)}\n", c.typename(resultType, e))
	// Go keeps an in-allocation pointer when the resulting capacity is zero.
	// An end pointer would otherwise fail to retain a precisely sized GC object.
	body.WriteString(" if result.capacity > 0 {result.data=*source.data[low]}\n return result\n")
	c.active.externs = append(c.active.externs, helper+" :: ("+strings.Join(params, ",")+") -> "+c.typename(resultType, e)+" {\n"+body.String()+"}\n")
	return c.managedRoot(helper+"("+strings.Join(args, ",")+")", resultType), true
}
func (c *converter) nativeSliceBuiltin(e *ast.CallExpr, name string) (string, bool) {
	if c.managed == nil || c.active.generated {
		return "", false
	}
	switch name {
	case "make":
		typ := c.info.TypeOf(e)
		slice := nativeSliceType(typ)
		if slice == nil {
			return "", false
		}
		if c.sizes.Sizeof(slice.Elem()) == 0 {
			return c.fail(e, "zero-size Go slice elements require checked target layouts"), true
		}
		if len(e.Args) < 2 || len(e.Args) > 3 {
			return c.fail(e, "slice make requires checked length and capacity"), true
		}
		helper := c.fresh("GoNativeMakeSlice_")
		element := c.typename(slice.Elem(), e)
		desc := c.managedType(slice.Elem(), e)
		params := "execution: *GoManagedExecution,frame: s64,slot: s64,length: s64"
		args := []string{"__go_execution", "__go_frame", fmt.Sprint(c.managedSlot()), "cast(s64)(" + c.expr(e.Args[1]) + ")"}
		capacity := "length"
		if len(e.Args) == 3 {
			params += ",capacity: s64"
			capacity = "capacity"
			args = append(args, "cast(s64)("+c.expr(e.Args[2])+")")
		}
		c.active.externs = append(c.active.externs, fmt.Sprintf("%s :: (%s) -> %s {\n result:=GoSliceMake(*execution.gc,(%s).layout,length,%s,%s)\n GoFrameSet(*execution.gc,frame,slot*cast(s64)size_of(usize),result.data)\n return %s\n}\n", helper, params, c.typename(typ, e), c.managedDescriptor(desc, "execution"), capacity, nativeSliceGrowthSize(slice.Elem()), nativeSliceResult("result", element)))
		return c.managedRoot(helper+"("+strings.Join(args, ",")+")", typ), true
	case "append":
		return c.nativeSliceAppend(e), true
	case "copy", "clear":
		if len(e.Args) == 0 || nativeSliceType(c.info.TypeOf(e.Args[0])) == nil {
			return "", false
		}
		return c.nativeSliceCopyClear(e, name), true
	}
	return "", false
}
func (c *converter) nativeSliceAppend(e *ast.CallExpr) string {
	typ := c.info.TypeOf(e)
	slice := nativeSliceType(typ)
	if slice == nil || len(e.Args) < 1 {
		return c.fail(e, "append needs a checked slice")
	}
	if c.sizes.Sizeof(slice.Elem()) == 0 {
		return c.fail(e, "zero-size Go slice elements require checked target layouts")
	}
	helper := c.fresh("GoNativeAppend_")
	element := c.typename(slice.Elem(), e)
	desc := c.managedType(slice.Elem(), e)
	params := []string{"execution: *GoManagedExecution", "frame: s64", "slot: s64", "value: " + c.typename(typ, e)}
	args := []string{"__go_execution", "__go_frame", fmt.Sprint(c.managedSlot()), c.exprAs(e.Args[0], typ)}
	var body strings.Builder
	body.WriteString(" old: GoSlice=" + nativeSliceRaw("value") + "\n")
	if e.Ellipsis.IsValid() {
		sourceType := c.info.TypeOf(e.Args[1])
		params = append(params, "source: "+c.typename(sourceType, e))
		args = append(args, c.exprAs(e.Args[1], sourceType))
		if basic, ok := sourceType.Underlying().(*types.Basic); ok && basic.Info()&types.IsString != 0 {
			body.WriteString(" incoming: GoSlice=.{data=GoStringData(source),count=cast(s64)source.count,capacity=cast(s64)source.count}\n")
		} else {
			body.WriteString(" incoming: GoSlice=" + nativeSliceRaw("source") + "\n")
		}
		body.WriteString(" if incoming.count == 0 {return value}\n if incoming.count > cast(s64)((~cast(usize)0)>>1)-old.count {GoPanicRuntime(*execution.gc,\"runtime error: growslice: len out of range\");return .{}}\n")
		fmt.Fprintf(&body, " result:=GoSliceGrowSized(*execution.gc,old,old.count+incoming.count,(%s).layout,cast(s64)size_of(%s),%s)\n GoFrameSet(*execution.gc,frame,slot*cast(s64)size_of(usize),result.data)\n target: GoSlice=.{data=cast(*void)(cast(usize)result.data+cast(usize)(old.count*cast(s64)size_of(%s))),count=incoming.count,capacity=incoming.count}\n unused GoSliceCopy(target,incoming,cast(s64)size_of(%s))\n", c.managedDescriptor(desc, "execution"), element, nativeSliceGrowthSize(slice.Elem()), element, element)
	} else {
		for i, arg := range e.Args[1:] {
			params = append(params, fmt.Sprintf("arg_%d: %s", i, element))
			args = append(args, c.exprAs(arg, slice.Elem()))
		}
		if len(e.Args) == 1 {
			return c.exprAs(e.Args[0], typ)
		}
		fmt.Fprintf(&body, " if %d > cast(s64)((~cast(usize)0)>>1)-old.count {GoPanicRuntime(*execution.gc,\"runtime error: growslice: len out of range\");return .{}}\n", len(e.Args)-1)
		fmt.Fprintf(&body, " result:=GoSliceGrowSized(*execution.gc,old,old.count+%d,(%s).layout,cast(s64)size_of(%s),%s)\n GoFrameSet(*execution.gc,frame,slot*cast(s64)size_of(usize),result.data)\n data:=cast(*%s)result.data\n", len(e.Args)-1, c.managedDescriptor(desc, "execution"), element, nativeSliceGrowthSize(slice.Elem()), element)
		for i := range e.Args[1:] {
			fmt.Fprintf(&body, " GoManagedCopy(cast(*void)*data[old.count+%d],cast(*void)*arg_%d,cast(s64)size_of(%s))\n", i, i, element)
		}
	}
	body.WriteString(" return " + nativeSliceResult("result", element) + "\n")
	c.active.externs = append(c.active.externs, helper+" :: ("+strings.Join(params, ",")+") -> "+c.typename(typ, e)+" {\n"+body.String()+"}\n")
	return c.managedRoot(helper+"("+strings.Join(args, ",")+")", typ)
}
func (c *converter) nativeSliceCopyClear(e *ast.CallExpr, name string) string {
	typ := c.info.TypeOf(e.Args[0])
	slice := nativeSliceType(typ)
	element := c.typename(slice.Elem(), e)
	helper := c.fresh("GoNative" + camel(name) + "_")
	params := []string{"target: " + c.typename(typ, e)}
	args := []string{c.exprAs(e.Args[0], typ)}
	result := ""
	body := ""
	if name == "copy" {
		sourceType := c.info.TypeOf(e.Args[1])
		params = append(params, "source: "+c.typename(sourceType, e))
		args = append(args, c.exprAs(e.Args[1], sourceType))
		result = " -> isize"
		raw := nativeSliceRaw("source")
		if nativeSliceType(sourceType) == nil {
			raw = ".{data=GoStringData(source),count=cast(s64)source.count,capacity=cast(s64)source.count}"
		}
		body = " dest: GoSlice=" + nativeSliceRaw("target") + "\n from: GoSlice=" + raw + "\n return cast(isize)GoSliceCopy(dest,from,cast(s64)size_of(" + element + "))\n"
	} else {
		body = " bytes:=cast(*u8)target.data\n for index: cast(s64)0..cast(s64)target.count*cast(s64)size_of(" + element + ")-1 {bytes[index]=0}\n"
	}
	c.active.externs = append(c.active.externs, helper+" :: ("+strings.Join(params, ",")+")"+result+" {\n"+body+"}\n")
	return helper + "(" + strings.Join(args, ",") + ")"
}
func (c *converter) nativeSlicesCall(e *ast.CallExpr, pkg, symbol string) (string, bool) {
	if c.managed == nil || c.active.generated || pkg != "slices" || (symbol != "Grow" && symbol != "Clip") {
		return "", false
	}
	typ := c.info.TypeOf(e)
	slice := nativeSliceType(typ)
	if slice == nil || len(e.Args) != 1 && symbol == "Clip" || len(e.Args) != 2 && symbol == "Grow" {
		return c.fail(e, "slices capacity call requires checked arguments"), true
	}
	helper := c.fresh("GoNative" + symbol + "_")
	params := []string{"execution: *GoManagedExecution", "frame: s64", "slot: s64", "value: " + c.typename(typ, e)}
	args := []string{"__go_execution", "__go_frame", fmt.Sprint(c.managedSlot()), c.exprAs(e.Args[0], typ)}
	var body strings.Builder
	if symbol == "Clip" {
		body.WriteString(" value.capacity=value.count\n return value\n")
	} else {
		params = append(params, "extra: isize")
		args = append(args, c.exprAs(e.Args[1], types.Typ[types.Int]))
		element := c.typename(slice.Elem(), e)
		desc := c.managedType(slice.Elem(), e)
		body.WriteString(" if extra < 0 {GoPanicString(*execution.gc,\"cannot be negative\");return .{}}\n if extra <= value.capacity-value.count {return value}\n if cast(s64)extra > cast(s64)((~cast(usize)0)>>1)-cast(s64)value.count {GoPanicRuntime(*execution.gc,\"runtime error: growslice: len out of range\");return .{}}\n old: GoSlice=" + nativeSliceRaw("value") + "\n old.count=old.capacity\n")
		fmt.Fprintf(&body, " result:=GoSliceGrowSized(*execution.gc,old,cast(s64)value.count+cast(s64)extra,(%s).layout,cast(s64)size_of(%s),%s)\n GoFrameSet(*execution.gc,frame,slot*cast(s64)size_of(usize),result.data)\n result.count=cast(s64)value.count\n return %s\n", c.managedDescriptor(desc, "execution"), element, nativeSliceGrowthSize(slice.Elem()), nativeSliceResult("result", element))
	}
	c.active.externs = append(c.active.externs, helper+" :: ("+strings.Join(params, ",")+") -> "+c.typename(typ, e)+" {\n"+body.String()+"}\n")
	return c.managedRoot(helper+"("+strings.Join(args, ",")+")", typ), true
}

// Recursively reject an ABI boundary that could erase a native slice header.
func containsNativeSlice(t types.Type) bool {
	seen := map[types.Type]bool{}
	var visit func(types.Type) bool
	visit = func(t types.Type) bool {
		if t == nil || seen[t] {
			return false
		}
		seen[t] = true
		switch u := t.Underlying().(type) {
		case *types.Slice:
			return true
		case *types.Pointer:
			return visit(u.Elem())
		case *types.Array:
			return visit(u.Elem())
		case *types.Map:
			return visit(u.Key()) || visit(u.Elem())
		case *types.Chan:
			return visit(u.Elem())
		case *types.Struct:
			for i := 0; i < u.NumFields(); i++ {
				if visit(u.Field(i).Type()) {
					return true
				}
			}
		case *types.Tuple:
			for i := 0; i < u.Len(); i++ {
				if visit(u.At(i).Type()) {
					return true
				}
			}
		case *types.Signature:
			return visit(u.Params()) || visit(u.Results()) || (u.Recv() != nil && visit(u.Recv().Type()))
		case *types.Interface:
			// A dynamic value may hold a native slice (possibly nested).
			// Foreign interfaces require an invocation adapter, not flow guesses.
			return true
		}
		return false
	}
	return visit(t)
}
func (c *converter) nativeSliceForeignBoundary(e *ast.CallExpr) bool {
	if c.managed == nil || c.active.generated {
		return false
	}
	if containsNativeSlice(c.info.TypeOf(e.Fun)) {
		return true
	}
	for _, arg := range e.Args {
		if containsNativeSlice(c.info.TypeOf(arg)) {
			return true
		}
	}
	return false
}

// Allocator rounding follows Go's target ABI, independently of the physical
// storage layout used by the Ziran runtime (notably string/slice lengths).
func nativeSliceGrowthSize(element types.Type) string {
	wide := types.SizesFor("gc", "amd64").Sizeof(element)
	narrow := types.SizesFor("gc", "386").Sizeof(element)
	return fmt.Sprintf("(ifx size_of(usize)==4 then cast(s64)%d else cast(s64)%d)", narrow, wide)
}

// The existing non-managed ABI can carry borrowed length-only slice views.
// Select that ABI only when the entire checked native package graph cannot
// observe spare capacity or retain a view in managed storage. Once required,
// the capacity header is uniform throughout the graph, including callees.
func (c *converter) nativeSlicesNeedManaged() bool {
	needed := false
	for _, file := range c.files {
		if module := c.modules[file]; module == nil || module.generated {
			continue
		}
		ast.Inspect(file, func(node ast.Node) bool {
			if needed {
				return false
			}
			switch n := node.(type) {
			case *ast.FuncDecl:
				fn, _ := c.object(n.Name).(*types.Func)
				if fn != nil {
					sig := fn.Type().(*types.Signature)
					for i := 0; i < sig.Results().Len(); i++ {
						needed = needed || nativeContainsSlice(sig.Results().At(i).Type(), nil)
					}
				}
			case *ast.SliceExpr:
				if n.Slice3 {
					needed = true
				} else if nativeSliceType(c.info.TypeOf(n.X)) != nil {
					needed = !c.nativeSliceViewBounded(n)
				}
			case *ast.CallExpr:
				if builtin, ok := c.info.Uses[ident(n.Fun)].(*types.Builtin); ok {
					switch builtin.Name() {
					case "append", "make":
						needed = nativeSliceType(c.info.TypeOf(n)) != nil
					case "cap", "copy", "clear":
						needed = len(n.Args) != 0 && nativeSliceType(c.info.TypeOf(n.Args[0])) != nil
					}
					break
				}
				if c.info.Types[n.Fun].IsType() {
					needed = nativeSliceType(c.info.TypeOf(n)) != nil
					break
				}
				var fn *types.Func
				if id := ident(n.Fun); id != nil {
					fn, _ = c.object(id).(*types.Func)
				} else if sel, ok := n.Fun.(*ast.SelectorExpr); ok {
					fn, _ = c.object(sel.Sel).(*types.Func)
				}
				if fn == nil || !c.localPackage(fn.Pkg()) {
					for _, arg := range n.Args {
						needed = needed || nativeContainsSlice(c.info.TypeOf(arg), nil)
					}
					needed = needed || nativeContainsSlice(c.info.TypeOf(n), nil)
				}
			case *ast.ValueSpec:
				for _, name := range n.Names {
					obj := c.object(name)
					if obj != nil && c.packageObject(obj) && nativeContainsSlice(obj.Type(), nil) {
						needed = true
					}
				}
			case ast.Expr:
				typ := c.info.TypeOf(n)
				if typ != nil && nativeSliceType(typ) == nil {
					// Nested slices and pointers to headers are retained storage,
					// whereas direct borrowed parameters/locals remain length views.
					switch typ.Underlying().(type) {
					case *types.Array, *types.Struct, *types.Pointer:
						needed = nativeContainsSlice(typ, nil)
					}
				}
			}
			return !needed
		})
	}
	return needed
}

func nativeContainsSlice(typ types.Type, seen map[types.Type]bool) bool {
	if typ == nil {
		return false
	}
	if seen == nil {
		seen = make(map[types.Type]bool)
	}
	typ = types.Unalias(typ)
	if seen[typ] {
		return false
	}
	seen[typ] = true
	switch t := typ.Underlying().(type) {
	case *types.Slice:
		return true
	case *types.Pointer:
		return nativeContainsSlice(t.Elem(), seen)
	case *types.Array:
		return nativeContainsSlice(t.Elem(), seen)
	case *types.Struct:
		for i := 0; i < t.NumFields(); i++ {
			if nativeContainsSlice(t.Field(i).Type(), seen) {
				return true
			}
		}
	case *types.Tuple:
		for i := 0; i < t.Len(); i++ {
			if nativeContainsSlice(t.At(i).Type(), seen) {
				return true
			}
		}
	}
	return false
}

// A length-only ABI must prove reslicing stays within the source view. Restrict
// len(s) to the same stable identifier: repeated calls may produce other slices.
func (c *converter) nativeSliceViewBounded(e *ast.SliceExpr) bool {
	if e.Slice3 {
		return false
	}
	if e.High == nil {
		return true
	}
	if high, ok := intValue(c, e.High); ok && high == 0 {
		return true
	}
	call, ok := ast.Unparen(e.High).(*ast.CallExpr)
	if !ok || len(call.Args) != 1 {
		return false
	}
	builtin, _ := c.info.Uses[ident(call.Fun)].(*types.Builtin)
	source, sourceOK := ast.Unparen(e.X).(*ast.Ident)
	bound, boundOK := ast.Unparen(call.Args[0]).(*ast.Ident)
	return builtin != nil && builtin.Name() == "len" && sourceOK && boundOK && c.object(source) == c.object(bound)
}
