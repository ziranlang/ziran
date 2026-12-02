package main

import (
	"fmt"
	"go/ast"
	"go/token"
	"go/types"
	"strings"
)

type managedConversion struct {
	json      bool
	cells     map[types.Object]bool
	functions []managedFunctionType
	results   []managedResultType
	types     []managedType
	frames    []string
	frame     *managedFrame
	entry     string
	panics    map[*module]string
}
type managedType struct {
	jsonPointer                   string
	typ                           types.Type
	name, base, kind, equal, hash string
	elem                          string
	direct                        bool
	owner                         *module
	init                          string
	lazy                          bool
	fields                        []string
	length                        int64
	methods                       []*types.Selection
}
type managedFrame struct {
	name     string
	slots    int
	bindings map[types.Object]int
	heap     map[types.Object]bool
}

func (c *converter) discoverManaged() {
	for _, f := range c.files {
		if c.modules[f] == nil || c.modules[f].generated {
			continue
		}
		ast.Inspect(f, func(n ast.Node) bool {
			if decl, ok := n.(*ast.TypeSpec); ok {
				if _, function := c.info.TypeOf(decl.Type).Underlying().(*types.Signature); function {
					c.managed = &managedConversion{}
				}
			}
			if literal, ok := n.(*ast.CompositeLit); ok {
				if _, slice := c.info.TypeOf(literal).Underlying().(*types.Slice); slice {
					c.managed = &managedConversion{}
				}
			}
			if address, ok := n.(*ast.UnaryExpr); ok && address.Op == token.AND {
				if _, literal := ast.Unparen(address.X).(*ast.CompositeLit); literal {
					c.managed = &managedConversion{}
				}
			}
			if decl, ok := n.(*ast.FuncDecl); ok {
				if fn, ok := c.object(decl.Name).(*types.Func); ok && (fn.Type().(*types.Signature).Results().Len() > 1 || hasNamedResults(fn.Type().(*types.Signature))) {
					c.managed = &managedConversion{}
				}
			}
			if _, ok := n.(*ast.FuncLit); ok {
				c.managed = &managedConversion{}
			}
			if exp, ok := n.(ast.Expr); ok {
				if t := c.info.TypeOf(exp); t != nil {
					if managedJSONType(t) != "" || managedBuilderType(t) || managedOnceType(t) || nativeMapType(t) != nil {
						c.managed = &managedConversion{}
					}
					if _, ok := t.Underlying().(*types.Interface); ok {
						c.managed = &managedConversion{}
					}
				}
			}
			call, ok := n.(*ast.CallExpr)
			if !ok {
				return true
			}
			if sig, ok := c.info.TypeOf(call.Fun).(*types.Signature); ok && sig.Variadic() && !call.Ellipsis.IsValid() && len(call.Args) >= sig.Params().Len() {
				if fn, ok := c.info.Uses[ident(call.Fun)].(*types.Func); ok && c.localPackage(fn.Pkg()) {
					c.managed = &managedConversion{}
				}
			}
			if builtin, ok := c.info.Uses[ident(call.Fun)].(*types.Builtin); ok && (builtin.Name() == "panic" || builtin.Name() == "new") {
				c.managed = &managedConversion{}
			}
			pkg, name := c.foreignSymbol(call.Fun)
			if jsonPackage(pkg) || managedSortSymbol(pkg, name) || managedUTF8Symbol(pkg, name) || pkg == "sync" && name == "OnceValue" {
				c.managed = &managedConversion{}
			}
			if pkg == "fmt" && (name == "Sprintf" || name == "Sprint" || name == "Sprintln" || name == "Errorf") || pkg == "errors" && name == "New" {
				c.managed = &managedConversion{}
			}
			return true
		})
	}
	if c.nativeSlicesNeedManaged() || c.nativeNeedsStartup() {
		c.managed = &managedConversion{}
	}

	if c.managed != nil {
		for _, file := range c.files {
			for _, imp := range file.Imports {
				if jsonPackage(strings.Trim(imp.Path.Value, "\"")) {
					c.managed.json = true
				}
			}
		}
	}
	if c.managed != nil && c.entry != nil {
		b := c.bindings[c.entry]
		c.managed.entry = b.name
		b.name = c.fresh("go_managed_body_")
		c.bindings[c.entry] = b
	}
}
func (c *converter) managedType(t types.Type, node ast.Node) string {
	t = types.Default(types.Unalias(t))
	if managedOnceType(t) {
		return c.fail(node, "Go Once interface boxing requires checked runtime field and method descriptors")
	}
	if managedBuilderType(t) {
		return c.fail(node, "Go Builder interface boxing requires checked runtime field and method descriptors")
	}
	for _, d := range c.managed.types {
		if types.Identical(d.typ, t) {
			return d.name
		}
	}
	if managedJSONType(t) != "" {
		return c.managedJSONDescriptor(t, node)
	}
	switch u := t.Underlying().(type) {
	case *types.Map:
		return c.managedMapType(t, node)
	case *types.Pointer:
		return c.managedPointerType(t, node)
	case *types.Struct, *types.Array, *types.Slice, *types.Signature:
		return c.managedAggregateType(t, node)
	case *types.Interface:
		if !u.Empty() {
			return c.managedInterfaceType(t, node)
		}
		d := managedType{typ: t, name: fmt.Sprintf("type_%d", len(c.managed.types)), base: "GoAny", kind: "Interface", equal: "Any", hash: "Any"}
		c.managed.types = append(c.managed.types, d)
		return d.name
	}
	basic, ok := t.Underlying().(*types.Basic)
	if !ok {
		return c.fail(node, "managed interface boxing for %s needs a traced aggregate descriptor", t)
	}
	d := managedType{typ: t, name: fmt.Sprintf("type_%d", len(c.managed.types)), base: c.typename(basic, node)}
	switch basic.Kind() {
	case types.Bool:
		d.kind = "Bool"
		d.equal = "Bits8"
	case types.Int:
		d.kind = "Int"
		d.equal = "Bits64"
	case types.Int8:
		d.kind = "Int8"
		d.equal = "Bits8"
	case types.Int16:
		d.kind = "Int16"
		d.equal = "Bits16"
	case types.Int32:
		d.kind = "Int32"
		d.equal = "Bits32"
	case types.Int64:
		d.kind = "Int64"
		d.equal = "Bits64"
	case types.Uint:
		d.kind = "Uint"
		d.equal = "Bits64"
	case types.Uint8:
		d.kind = "Uint8"
		d.equal = "Bits8"
	case types.Uint16:
		d.kind = "Uint16"
		d.equal = "Bits16"
	case types.Uint32:
		d.kind = "Uint32"
		d.equal = "Bits32"
	case types.Uint64:
		d.kind = "Uint64"
		d.equal = "Bits64"
	case types.Float32:
		d.kind = "Float32"
		d.equal = "Float32"
	case types.Float64:
		d.kind = "Float64"
		d.equal = "Float64"
	case types.String:
		d.kind = "String"
		d.equal = "String"
	default:
		return c.fail(node, "managed scalar boxing for %s is not implemented", t)
	}
	d.hash = d.equal
	d.methods = managedMethodSet(t)
	if len(d.methods) > 0 {
		d.owner = c.active
		d.init = c.fresh("GoManagedDescribe_")
	}
	index := len(c.managed.types)
	c.managed.types = append(c.managed.types, d)
	if c.managed.json && managedJSONNeedsPointer(t) {
		if d.init == "" {
			d.owner = c.active
			d.init = c.fresh("GoManagedDescribe_")
		}
		d.jsonPointer = c.managedType(types.NewPointer(t), node)
		c.managed.types[index] = d
	}
	if d.init != "" {
		var b strings.Builder
		fmt.Fprintf(&b, "%s :: (execution: *GoManagedExecution) -> *GoType {\n if execution.%s_state != 0 {return *execution.%s}\n execution.%s_state=1\n", d.init, d.name, d.name, d.name)
		if d.jsonPointer != "" {
			fmt.Fprintf(&b, " execution.%s.jsonPointer=%s\n", d.name, c.managedDescriptor(d.jsonPointer, "execution"))
		}
		c.managedFillMethods(&b, d, node)
		fmt.Fprintf(&b, " execution.%s_state=2\n return *execution.%s\n}\n", d.name, d.name)
		c.active.externs = append(c.active.externs, b.String())
	}
	return d.name
}
func (c *converter) managedSlot() int { return c.managedReserve(1) }
func (c *converter) managedFormat(call *ast.CallExpr) (string, bool) {
	if c.managed == nil {
		return "", false
	}
	pkg, name := c.foreignSymbol(call.Fun)
	runtime := ""
	fixed := 0
	result := "string"
	switch {
	case pkg == "fmt":
		switch name {
		case "Sprintf":
			runtime = "GoSprintf"
			fixed = 1
		case "Sprint":
			runtime = "GoSprint"
		case "Sprintln":
			runtime = "GoSprintln"
		case "Errorf":
			runtime = "GoErrorf"
			fixed = 1
			result = "GoIface"
		}
	case pkg == "errors" && name == "New":
		runtime = "GoErrorsNew"
		fixed = 1
		result = "GoIface"
	}
	if runtime == "" {
		return "", false
	}
	if c.managed.frame == nil {
		return c.fail(call, "managed formatting requires an execution context"), true
	}
	if call.Ellipsis.IsValid() {
		var args = []string{"*__go_execution.gc"}
		for i, arg := range call.Args {
			if i < fixed {
				args = append(args, c.exprAs(arg, types.Typ[types.String]))
				continue
			}
			slice, ok := c.info.TypeOf(arg).Underlying().(*types.Slice)
			if !ok {
				return c.fail(arg, "format spread requires an interface slice"), true
			}
			inter, ok := slice.Elem().Underlying().(*types.Interface)
			if !ok || !inter.Empty() {
				return c.fail(arg, "format spread requires an empty-interface slice"), true
			}
			args = append(args, c.nativeSliceView(c.managedRoot(c.expr(arg), c.info.TypeOf(arg)), c.info.TypeOf(arg), arg))
		}
		return runtime + "(" + strings.Join(args, ", ") + ")", true
	}
	helper := c.fresh("GoManagedFormat_")
	params := []string{"__go_execution: *GoManagedExecution"}
	args := []string{"__go_execution"}
	var desc []string
	for i, arg := range call.Args {
		t := types.Default(c.info.TypeOf(arg))
		typ := "string"
		if i >= fixed {
			typ = c.typename(t, arg)
			if inter, ok := t.Underlying().(*types.Interface); ok {
				if inter.Empty() {
					desc = append(desc, "@any")
				} else {
					desc = append(desc, "@iface")
				}
			} else {
				desc = append(desc, c.managedType(t, arg))
			}
		}
		params = append(params, fmt.Sprintf("arg_%d: %s", i, typ))
		args = append(args, c.expr(arg))
	}
	var body strings.Builder
	fmt.Fprintf(&body, "%s :: (%s) -> %s {\n gc := *__go_execution.gc\n", helper, strings.Join(params, ", "), result)
	for _, d := range desc {
		if d != "@any" && d != "@iface" {
			fmt.Fprintf(&body, " unused %s\n", c.managedDescriptor(d, "__go_execution"))
		}
	}
	n := len(desc)
	layoutField := c.fresh("fmt_layout_")
	c.managed.frames = append(c.managed.frames, layoutField)
	fmt.Fprintf(&body, " if __go_execution.%s < 0 {\n", layoutField)
	fmt.Fprintf(&body, " layout := GoLayoutBegin(*gc.registry, %d * cast(s64)size_of(usize), cast(s64)size_of(usize))\n", n+1)
	for i := 0; i <= n; i++ {
		fmt.Fprintf(&body, " GoLayoutPointer(*gc.registry, layout, %d * cast(s64)size_of(usize))\n", i)
	}
	fmt.Fprintf(&body, " unused GoLayoutEnd(*gc.registry, layout)\n __go_execution.%s = layout\n }\n frame := GoFrameOpen(gc, __go_execution.%s)\n defer GoFrameClose(gc, frame)\n", layoutField, layoutField)
	if n > 0 {
		fmt.Fprintf(&body, " data := cast(*GoAny)GoNewElements(gc, GoLayoutAny(gc), %d)\n GoFrameSet(gc, frame, 0, cast(*void)data)\n", n)
		for i, d := range desc {
			if d == "@any" || d == "@iface" {
				value := fmt.Sprintf("arg_%d", i+fixed)
				if d == "@iface" {
					value = "GoAnyOf(" + value + ")"
				}
				fmt.Fprintf(&body, " data[%d] = %s\n", i, value)
				continue
			}
			typ := c.managed.types[0].base
			for _, item := range c.managed.types {
				if item.name == d {
					typ = item.base
					break
				}
			}
			direct := false
			for _, item := range c.managed.types {
				if item.name == d {
					direct = item.direct
					break
				}
			}
			if direct {
				fmt.Fprintf(&body, " data[%d] = .{type = *__go_execution.%s, data = cast(*void)arg_%d}\n", i, d, i+fixed)
				continue
			}
			fmt.Fprintf(&body, " box_%d := GoBox(gc, *__go_execution.%s)\n GoFrameSet(gc, frame, %d * cast(s64)size_of(usize), box_%d)\n GoManagedCopy(box_%d, cast(*void)*arg_%d, cast(s64)size_of(%s))\n data[%d] = .{type = *__go_execution.%s, data = box_%d}\n", i, d, i+1, i, i, i+fixed, typ, i, d, i)
		}
	}
	var invoke []string
	invoke = append(invoke, "gc")
	if fixed == 1 {
		invoke = append(invoke, "arg_0")
	}
	if runtime != "GoErrorsNew" {
		if n > 0 {
			invoke = append(invoke, fmt.Sprintf("data[:%d]", n))
		} else {
			body.WriteString(" empty: []GoAny\n")
			invoke = append(invoke, "empty")
		}
	}
	fmt.Fprintf(&body, " return %s(%s)\n}", runtime, strings.Join(invoke, ", "))
	c.active.externs = append(c.active.externs, body.String())
	return helper + "(" + strings.Join(args, ", ") + ")", true
}
func (c *converter) managedModule() []byte {
	var b strings.Builder
	b.WriteString("#import \"go_runtime\"\n#import \"go_runtime_values\"\n#import \"go_fmt\"\n#import \"go_runtime_platform\"\nGoManagedExecution :: struct {\n gc: GoContext\n")
	if len(c.managed.panics) > 0 {
		b.WriteString(" native_panic_printing: bool\n")
	}
	if c.nativeStartup != nil && len(c.nativeStartup.orderedGlobals) > 0 {
		b.WriteString(" native_global_frame: s64\n")
		for _, global := range c.nativeStartup.orderedGlobals {
			fmt.Fprintf(&b, " %s: *void\n", global.field)
		}
	}
	for _, d := range c.managed.types {
		fmt.Fprintf(&b, " %s: GoType\n", d.name)
		if d.init != "" {
			fmt.Fprintf(&b, " %s_state: s32\n", d.name)
		}
		if len(d.methods) > 0 {
			fmt.Fprintf(&b, " %s_methods: [%d]GoMethod\n", d.name, len(d.methods))
		}
		if len(d.fields) > 0 {
			fmt.Fprintf(&b, " %s_fields: [%d]GoField\n", d.name, len(d.fields))
		}
	}
	for _, f := range c.managed.frames {
		fmt.Fprintf(&b, " %s: s32\n", f)
	}
	b.WriteString("}\nGoManagedBegin :: (execution: *GoManagedExecution) {\n gc := *execution.gc\n GoContextInit(gc)\n")
	if len(c.managed.panics) > 0 {
		b.WriteString(" execution.native_panic_printing=false\n")
	}
	for _, f := range c.managed.frames {
		fmt.Fprintf(&b, " execution.%s = -1\n", f)
	}
	for _, d := range c.managed.types {
		if d.init != "" {
			fmt.Fprintf(&b, " execution.%s_state=0\n", d.name)
		}
	}
	for _, d := range c.managed.types {
		if d.lazy {
			continue
		}
		key := types.TypeString(d.typ, func(p *types.Package) string { return p.Path() })
		name := types.TypeString(d.typ, func(p *types.Package) string { return p.Name() })
		name = strings.ReplaceAll(name, "interface{}", "interface {}")
		fmt.Fprintf(&b, " execution.%s.key = %s\n execution.%s.name = %s\n execution.%s.kind = .%s\n execution.%s.size = cast(s64)size_of(%s)\n", d.name, quote(key), d.name, quote(name), d.name, d.kind, d.name, d.base)
		if d.direct {
			fmt.Fprintf(&b, " execution.%s.layout = GoLayoutBegin(*gc.registry, cast(s64)size_of(*void), cast(s64)size_of(*void))\n GoLayoutPointer(*gc.registry, execution.%s.layout, 0)\n if !GoLayoutEnd(*gc.registry, execution.%s.layout) { GoFatalAbort(\"Go collector: invalid generated pointer storage\") }\n execution.%s.direct = true\n execution.%s.elem = *execution.%s\n", d.name, d.name, d.name, d.name, d.name, d.elem)
		} else if d.kind == "Interface" {
			fmt.Fprintf(&b, " execution.%s.layout=GoLayoutAny(gc)\n", d.name)
		} else if d.kind == "String" {
			fmt.Fprintf(&b, " execution.%s.layout = GoLayoutString(gc)\n", d.name)
		} else {
			fmt.Fprintf(&b, " execution.%s.layout = GoLayoutBegin(*gc.registry, cast(s64)size_of(%s), cast(s64)size_of(%s))\n unused GoLayoutEnd(*gc.registry, execution.%s.layout)\n", d.name, d.base, d.base, d.name)
		}
		fmt.Fprintf(&b, " execution.%s.equal = GoEqual%s\n execution.%s.hash = GoHash%s\n", d.name, d.equal, d.name, d.hash)
		if d.kind == "Int" || d.kind == "Uint" {
			fmt.Fprintf(&b, " if size_of(%s) == 4 { execution.%s.equal = GoEqualBits32; execution.%s.hash = GoHashBits32 }\n", d.base, d.name, d.name)
		}
		fmt.Fprintf(&b, " GoTypeRegister(gc, *execution.%s)\n", d.name)
	}
	if c.nativeStartup != nil && len(c.nativeStartup.orderedGlobals) > 0 {
		count := len(c.nativeStartup.orderedGlobals)
		fmt.Fprintf(&b, " layout:=GoLayoutBegin(*gc.registry,%d*cast(s64)size_of(usize),cast(s64)size_of(usize))\n", count)
		for i, global := range c.nativeStartup.orderedGlobals {
			fmt.Fprintf(&b, " execution.%s=null\n GoLayoutPointer(*gc.registry,layout,%d*cast(s64)size_of(usize))\n", global.field, i)
		}
		b.WriteString(" if !GoLayoutEnd(*gc.registry,layout) {GoFatalAbort(\"Go collector: invalid native global roots\")}\n execution.native_global_frame=GoFrameOpen(gc,layout)\n")
	}
	b.WriteString("}\nGoManagedEnd :: (execution:*GoManagedExecution) {\n")
	if c.nativeStartup != nil && len(c.nativeStartup.orderedGlobals) > 0 {
		b.WriteString(" GoFrameClose(*execution.gc,execution.native_global_frame)\n")
	}
	b.WriteString(" GoContextEnd(*execution.gc)\n")
	b.WriteString("}\nGoEqualManagedWordStorage :: (gc: *GoContext,a: *void,b: *void) -> bool {return (cast(*usize)a).* == (cast(*usize)b).*}\nGoHashManagedWordStorage :: (gc: *GoContext,value: *void,seed:u64) -> u64 { if size_of(usize)==4 {return GoHashBits32(gc,value,seed)}; return GoHashBits64(gc,value,seed) }\nGoManagedCopy :: (output: *void, input: *void, count: s64) {\n target := cast(*u8)output\n source := cast(*u8)input\n for i: cast(s64)0..count - 1 { target[i] = source[i] }\n}\nGoManagedRootString :: (execution: *GoManagedExecution, frame: s64, slot: s64, value: string) -> string {\n GoFrameSet(*execution.gc, frame, slot * cast(s64)size_of(usize), GoStringData(value))\n return value\n}\n")
	return []byte(b.String())
}

func (c *converter) managedPack(call *ast.CallExpr, slice types.Type, values []ast.Expr) string {
	if c.managed == nil || c.managed.frame == nil {
		return c.fail(call, "variadic argument packs require an owned execution context")
	}
	element := slice.Underlying().(*types.Slice).Elem()
	layout := ""
	if inter, ok := element.Underlying().(*types.Interface); ok && inter.Empty() {
		layout = "GoLayoutAny(*__go_execution.gc)"
	} else {
		layout = "(" + c.managedDescriptor(c.managedType(element, call), "__go_execution") + ").layout"
	}
	typ := c.typename(element, call)
	helper := c.fresh("GoManagedPack_")
	params := []string{"__go_execution: *GoManagedExecution", "frame: s64", "slot: s64"}
	args := []string{"__go_execution", "__go_frame", fmt.Sprint(c.managedSlot())}
	for i, v := range values {
		params = append(params, fmt.Sprintf("arg_%d: %s", i, typ))
		args = append(args, c.exprAs(v, element))
	}
	var body strings.Builder
	fmt.Fprintf(&body, "%s :: (%s) -> %s {\n data := cast(*%s)GoNewElements(*__go_execution.gc, %s, %d)\n GoFrameSet(*__go_execution.gc, frame, slot * cast(s64)size_of(usize), cast(*void)data)\n", helper, strings.Join(params, ", "), c.typename(slice, call), typ, layout, len(values))
	for i := range values {
		fmt.Fprintf(&body, " GoManagedCopy(cast(*void)*data[%d], cast(*void)*arg_%d, cast(s64)size_of(%s))\n", i, i, typ)
	}
	if c.active.generated {
		fmt.Fprintf(&body, " return data[:%d]\n}", len(values))
	} else {
		fmt.Fprintf(&body, " return .{data=data,count=%d,capacity=%d}\n}", len(values), len(values))
	}
	c.active.externs = append(c.active.externs, body.String())
	return helper + "(" + strings.Join(args, ", ") + ")"
}

func entryScalar(t types.Type) bool {
	b, ok := t.Underlying().(*types.Basic)
	return ok && b.Info()&(types.IsBoolean|types.IsInteger|types.IsFloat) != 0
}
