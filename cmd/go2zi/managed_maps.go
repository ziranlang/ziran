package main

import (
	"fmt"
	"go/ast"
	"go/constant"
	"go/token"
	"go/types"
	"io"
	"maps"
	"strings"
)

func nativeMapType(t types.Type) *types.Map {
	if t == nil {
		return nil
	}
	m, _ := t.Underlying().(*types.Map)
	return m
}

// A map is a traced runtime handle, not a pointer descriptor: maps themselves
// have no equality or hash operation, while their keys retain checked Go types.
func (c *converter) managedMapType(t types.Type, node ast.Node) string {
	m := nativeMapType(t)
	if c.managed.json && managedJSONOptionsKey(m.Key()) {
		return c.fail(node, "native JSON v2: Options map keys require concrete checked option identity")
	}
	index := len(c.managed.types)
	d := managedType{typ: t, name: fmt.Sprintf("type_%d", index), base: "*void", kind: "Map", owner: c.active, init: c.fresh("GoManagedDescribeMap_"), lazy: true}
	d.methods = managedMethodSet(t)
	c.managed.types = append(c.managed.types, d)
	key := c.managedType(m.Key(), node)
	d.elem = c.managedType(m.Elem(), node)
	if c.managed.json && managedJSONNeedsPointer(t) {
		d.jsonPointer = c.managedType(types.NewPointer(t), node)
	}
	c.managed.types[index] = d
	if c.err != nil {
		return d.name
	}
	c.active.stdlib["go_runtime_maps"] = true
	var b strings.Builder
	fmt.Fprintf(&b, "%s :: (execution: *GoManagedExecution) -> *GoType {\n if execution.%s_state != 0 {return *execution.%s}\n execution.%s_state=1\n gc:=*execution.gc\n descriptor:=*execution.%s\n", d.init, d.name, d.name, d.name, d.name)
	identity := types.TypeString(t, func(p *types.Package) string { return p.Path() })
	name := types.TypeString(t, func(p *types.Package) string { return p.Name() })
	fmt.Fprintf(&b, " descriptor.key=%s\n descriptor.name=%s\n descriptor.kind=.Map\n descriptor.size=cast(s64)size_of(*void)\n layout:=GoLayoutBegin(*gc.registry,descriptor.size,cast(s64)size_of(*void))\n GoLayoutPointer(*gc.registry,layout,0)\n if !GoLayoutEnd(*gc.registry,layout) {GoFatalAbort(\"Go collector: invalid native map layout\")}\n descriptor.layout=layout\n descriptor.mapKey=%s\n descriptor.elem=%s\n", quote(identity), quote(name), c.managedDescriptor(key, "execution"), c.managedDescriptor(d.elem, "execution"))
	if d.jsonPointer != "" {
		fmt.Fprintf(&b, " descriptor.jsonPointer=%s\n", c.managedDescriptor(d.jsonPointer, "execution"))
	}
	c.managedFillMethods(&b, d, node)
	fmt.Fprintf(&b, " GoTypeRegister(gc,descriptor)\n execution.%s_state=2\n return descriptor\n}\n", d.name)
	c.active.externs = append(c.active.externs, b.String())
	return d.name
}

func (c *converter) managedMapMake(t types.Type, hint string, node ast.Node) string {
	desc := c.managedType(t, node)
	helper := c.fresh("GoManagedMapMake_")
	c.active.stdlib["go_runtime_maps"] = true
	c.active.externs = append(c.active.externs, fmt.Sprintf("%s :: (execution: *GoManagedExecution,hint: isize) -> *void {return GoMapMake(*execution.gc,%s,cast(s64)hint)}\n", helper, c.managedDescriptor(desc, "execution")))
	return c.managedRoot(helper+"(__go_execution,"+hint+")", t)
}

// The runtime can allocate/rebuild its entries. All operand roots are installed
// by the caller before entering this helper, and copying publishes the value
// without another allocation or callback after obtaining the destination.
func (c *converter) managedMapStoreHelper(m *types.Map, node ast.Node) string {
	key, value := c.typename(m.Key(), node), c.typename(m.Elem(), node)
	name := c.fresh("GoManagedMapStore_")
	c.active.stdlib["go_runtime_maps"] = true
	c.active.externs = append(c.active.externs, fmt.Sprintf("%s :: (execution: *GoManagedExecution,table: *void,key: %s,value: %s) -> *void {\n target:=GoMapAssign(*execution.gc,table,cast(*void)*key)\n GoManagedCopy(target,cast(*void)*value,cast(s64)size_of(%s))\n return table\n}\n", name, key, value, value))
	return name
}

func (c *converter) managedMapLiteral(literal *ast.CompositeLit, t types.Type, m *types.Map) string {
	if c.managed == nil || c.managed.frame == nil {
		return c.fail(literal, "native map literal requires an owned execution context")
	}
	// A statement helper keeps global Unicode tables and ordinary local
	// literals independent of expression depth. Local references are borrowed
	// by address: earlier element calls may change a later element's value.
	name := c.fresh("GoManagedMapLiteral_")
	params := []string{"__go_execution: *GoManagedExecution", "__go_frame: s64"}
	args := []string{"__go_execution", "__go_frame"}
	saved := maps.Clone(c.bindings)
	defer func() { c.bindings = saved }()
	seen := make(map[types.Object]bool)
	ast.Inspect(literal, func(n ast.Node) bool {
		id, ok := n.(*ast.Ident)
		if !ok {
			return true
		}
		obj, ok := c.info.Uses[id].(*types.Var)
		if !ok || obj.IsField() || c.packageObject(obj) || seen[obj] || obj.Pos() >= literal.Pos() && obj.Pos() < literal.End() {
			return true
		}
		seen[obj] = true
		param := c.fresh("go_map_literal_ref_")
		params = append(params, param+": *"+c.typename(obj.Type(), literal))
		args = append(args, "*("+c.ref(obj)+")")
		c.bindings[obj] = binding{module: c.active, name: "(" + param + ").*"}
		return true
	})
	var body strings.Builder
	table := c.fresh("go_map_literal_")
	fmt.Fprintf(&body, " %s := %s\n", table, c.managedMapMake(t, fmt.Sprint(len(literal.Elts)), literal))
	store := c.managedMapStoreHelper(m, literal)
	for _, element := range literal.Elts {
		pair, ok := element.(*ast.KeyValueExpr)
		if !ok {
			return c.fail(element, "native map literal requires checked key-value entries")
		}
		key, value := c.fresh("go_map_literal_key_"), c.fresh("go_map_literal_value_")
		fmt.Fprintf(&body, " %s: %s = %s\n", key, c.typename(m.Key(), pair.Key), c.exprAs(pair.Key, m.Key()))
		fmt.Fprintf(&body, " %s: %s = %s\n", value, c.typename(m.Elem(), pair.Value), c.exprAs(pair.Value, m.Elem()))
		fmt.Fprintf(&body, " unused %s(__go_execution,%s,%s,%s)\n", store, table, key, value)
	}
	fmt.Fprintf(&body, " return %s\n", table)
	c.active.externs = append(c.active.externs, name+" :: ("+strings.Join(params, ",")+") -> *void {\n"+body.String()+"}\n")
	return c.managedRoot(name+"("+strings.Join(args, ",")+")", t)
}

func mapLookupTuple(m *types.Map, node ast.Node) *types.Tuple {
	return types.NewTuple(types.NewVar(node.Pos(), nil, "", m.Elem()), types.NewVar(node.Pos(), nil, "", types.Typ[types.Bool]))
}

func (c *converter) managedMapLookup(index *ast.IndexExpr, commaOK bool) string {
	m := nativeMapType(c.info.TypeOf(index.X))
	if c.managed == nil || c.managed.frame == nil || m == nil {
		return c.fail(index, "native map lookup requires checked managed storage")
	}
	mapType := c.info.TypeOf(index.X)
	table := c.exprAs(index.X, mapType)
	key := c.exprAs(index.Index, m.Key())
	desc := c.managedType(mapType, index)
	tuple := mapLookupTuple(m, index)
	resultType := c.typename(tuple, index)
	valueType := c.typename(m.Elem(), index)
	helper := c.fresh("GoManagedMapLookup_")
	var b strings.Builder
	fmt.Fprintf(&b, "%s :: (__go_execution: *GoManagedExecution,__go_frame: s64,table: *void,key: %s) -> %s {\n data:=GoMapLookup(*__go_execution.gc,%s,table,cast(*void)*key)\n value: %s\n result: %s\n if data != null {\n GoManagedCopy(cast(*void)*value,data,cast(s64)size_of(%s))\n result.value_1=true\n }\n", helper, c.typename(m.Key(), index), resultType, c.managedDescriptor(desc, "__go_execution"), valueType, resultType, valueType)
	value := c.managedRoot("value", m.Elem())
	fmt.Fprintf(&b, " result.value_0=%s\n return result\n}\n", c.managedResultStoredValue(m.Elem(), value, index))
	c.active.stdlib["go_runtime_maps"] = true
	c.active.externs = append(c.active.externs, b.String())
	packet := c.managedRoot(helper+"(__go_execution,__go_frame,"+table+","+key+")", tuple)
	if commaOK {
		return packet
	}
	return c.managedResultProjection(tuple, packet, 0, index)
}

func (c *converter) managedMapBuiltin(call *ast.CallExpr, name string) (string, bool) {
	if c.managed == nil || c.active.generated || len(call.Args) == 0 {
		return "", false
	}
	m := nativeMapType(c.info.TypeOf(call.Args[0]))
	if m == nil || name != "make" && name != "delete" && name != "clear" && name != "len" {
		return "", false
	}
	if c.managed.frame == nil {
		return c.fail(call, "native map builtin requires an owned execution context"), true
	}
	t := c.info.TypeOf(call.Args[0])
	if name == "make" {
		hint := "0"
		if len(call.Args) == 2 {
			hint = "cast(isize)(" + c.exprAs(call.Args[1], c.info.TypeOf(call.Args[1])) + ")"
		}
		return c.managedMapMake(t, hint, call), true
	}
	table := c.exprAs(call.Args[0], t)
	c.active.stdlib["go_runtime_maps"] = true
	if name == "len" {
		return "cast(isize)GoMapLen(" + table + ")", true
	}
	if name == "clear" {
		return "GoMapClear(*__go_execution.gc," + table + ")", true
	}
	desc := c.managedType(t, call)
	key := c.exprAs(call.Args[1], m.Key())
	helper := c.fresh("GoManagedMapDelete_")
	c.active.externs = append(c.active.externs, fmt.Sprintf("%s :: (execution: *GoManagedExecution,table: *void,key: %s) {GoMapDelete(*execution.gc,%s,table,cast(*void)*key)}\n", helper, c.typename(m.Key(), call), c.managedDescriptor(desc, "execution")))
	return helper + "(__go_execution," + table + "," + key + ")", true
}

func (c *converter) managedMapAssignment(s *ast.AssignStmt, out io.Writer, depth int) bool {
	if c.managed == nil || c.active.generated || len(s.Lhs) != 1 || len(s.Rhs) != 1 {
		return false
	}
	index, ok := ast.Unparen(s.Lhs[0]).(*ast.IndexExpr)
	if !ok {
		return false
	}
	m := nativeMapType(c.info.TypeOf(index.X))
	if m == nil {
		return false
	}
	// Emit separate operands: map and key precede RHS evaluation, but the
	// runtime nil-map check must occur only after RHS has been evaluated.
	table := c.managedSaveOperand(index.X, out, depth)
	key := c.fresh("go_map_key_")
	writeLine(out, depth, key+": "+c.typename(m.Key(), index)+" = "+c.exprAs(index.Index, m.Key()))
	rhs := s.Rhs[0]
	valueText := ""
	if s.Tok != token.ASSIGN {
		if s.Tok < token.ADD_ASSIGN || s.Tok > token.AND_NOT_ASSIGN {
			c.fail(s, "native map store requires a checked assignment operator")
			return true
		}
		// A map compound store evaluates its explicit RHS before loading the
		// entry: that call may replace, delete or grow the current entry.
		rhsType := c.info.TypeOf(rhs)
		shift := s.Tok == token.SHL_ASSIGN || s.Tok == token.SHR_ASSIGN
		if basic, ok := rhsType.Underlying().(*types.Basic); ok && basic.Info()&types.IsUntyped != 0 {
			rhsType = m.Elem()
			if shift {
				rhsType = types.Typ[types.Uint64]
			}
		}
		rhsValue := c.fresh("go_map_rhs_")
		writeLine(out, depth, rhsValue+": "+c.typename(rhsType, rhs)+" = "+c.exprAs(rhs, rhsType))
		read := &ast.IndexExpr{X: c.managedResultReference(c.info.TypeOf(index.X), table, index.X), Index: c.managedResultReference(m.Key(), key, index.Index), Lbrack: index.Lbrack, Rbrack: index.Rbrack}
		c.info.Types[read] = types.TypeAndValue{Type: m.Elem()}
		old := c.fresh("go_map_old_")
		writeLine(out, depth, old+": "+c.typename(m.Elem(), index)+" = "+c.managedMapLookup(read, false))
		if shift {
			valueText = c.managedMapShift(m.Elem(), rhsType, old, rhsValue, s)
		} else {
			binary := &ast.BinaryExpr{X: c.managedResultReference(m.Elem(), old, index), OpPos: s.TokPos, Op: s.Tok - token.ADD_ASSIGN + token.ADD, Y: c.managedResultReference(rhsType, rhsValue, rhs)}
			c.info.Types[binary] = types.TypeAndValue{Type: m.Elem()}
			rhs = binary
		}
	}
	value := c.fresh("go_map_value_")
	if valueText == "" {
		valueText = c.exprAs(rhs, m.Elem())
	}
	writeLine(out, depth, value+": "+c.typename(m.Elem(), index)+" = "+valueText)
	helper := c.managedMapStoreHelper(m, s)
	writeLine(out, depth, "unused "+helper+"(__go_execution,"+table+","+key+","+value+")")
	return true
}

func (c *converter) managedMapShift(t, countType types.Type, value, count string, s *ast.AssignStmt) string {
	name := c.fresh("GoManagedMapShift_")
	typ := c.typename(t, s)
	var b strings.Builder
	fmt.Fprintf(&b, "%s :: (%svalue: %s,count: %s) -> %s {\n", name, c.nativePanicParameters(), typ, c.typename(countType, s), typ)
	if countType.Underlying().(*types.Basic).Info()&types.IsUnsigned == 0 {
		b.WriteString(" if count < 0 {" + c.nativeRuntimePanic("runtime error: negative shift amount", "runtime.errorString", "gc") + "}\n")
	}
	fmt.Fprintf(&b, " if cast(u64)count >= cast(u64)size_of(%s)*8 {\n", typ)
	if s.Tok == token.SHR_ASSIGN && t.Underlying().(*types.Basic).Info()&types.IsUnsigned == 0 {
		b.WriteString(" if value < 0 {return -1}\n")
	}
	b.WriteString(" return 0\n }\n")
	op := "<<"
	if s.Tok == token.SHR_ASSIGN {
		op = ">>"
	}
	fmt.Fprintf(&b, " return value %s cast(%s)count\n}\n", op, typ)
	c.active.externs = append(c.active.externs, b.String())
	return name + "(" + c.nativePanicArguments() + value + "," + count + ")"
}

func (c *converter) managedMapIncDec(s *ast.IncDecStmt, out io.Writer, depth int) bool {
	index, ok := ast.Unparen(s.X).(*ast.IndexExpr)
	if !ok || c.managed == nil || c.active.generated || nativeMapType(c.info.TypeOf(index.X)) == nil {
		return false
	}
	one := &ast.BasicLit{ValuePos: s.TokPos, Kind: token.INT, Value: "1"}
	c.info.Types[one] = types.TypeAndValue{Type: types.Typ[types.UntypedInt], Value: constant.MakeInt64(1)}
	op := token.ADD_ASSIGN
	if s.Tok == token.DEC {
		op = token.SUB_ASSIGN
	}
	return c.managedMapAssignment(&ast.AssignStmt{Lhs: []ast.Expr{s.X}, TokPos: s.TokPos, Tok: op, Rhs: []ast.Expr{one}}, out, depth)
}

func (c *converter) managedMapRange(s *ast.RangeStmt, m *types.Map, label *ast.Ident, out io.Writer, depth int) bool {
	if c.managed == nil || c.managed.frame == nil {
		c.fail(s, "native map range requires an owned execution context")
		return true
	}
	for _, e := range []ast.Expr{s.Key, s.Value} {
		if e != nil && ident(e) == nil {
			c.fail(e, "map range assignment to a compound target requires checked simultaneous assignment")
			return true
		}
	}
	c.active.stdlib["go_runtime_maps"] = true
	writeLine(out, depth, "{")
	depth++
	table := c.managedSaveOperand(s.X, out, depth)
	iter := c.fresh("go_map_iter_")
	key, value := c.fresh("go_map_key_data_"), c.fresh("go_map_value_data_")
	writeLine(out, depth, iter+": GoMapIter")
	writeLine(out, depth, "GoMapIterInit("+table+",*"+iter+")")
	writeLine(out, depth, key+": *void")
	writeLine(out, depth, value+": *void")
	condition := "GoMapIterNext(*__go_execution.gc,*" + iter + ",*" + key + ",*" + value + ")"
	if label != nil {
		name := c.fresh("go_map_range_more_")
		c.bindLoop(label, name)
		defer delete(c.labels, c.object(label))
		condition = name + " := " + condition
	}
	writeLine(out, depth, c.loopPrefix(s.For)+"while "+condition+" {")
	// Copy and root both payloads before heap-bound loop variables can allocate.
	// No interior entry pointer survives a callback or a map rebuild.
	values := make([]string, 2)
	for i, e := range []ast.Expr{s.Key, s.Value} {
		if e == nil || ident(e).Name == "_" {
			continue
		}
		t, data := m.Key(), key
		if i == 1 {
			t, data = m.Elem(), value
		}
		local := c.fresh("go_map_range_copy_")
		writeLine(out, depth+1, local+": "+c.typename(t, e))
		writeLine(out, depth+1, "GoManagedCopy(cast(*void)*"+local+","+data+",cast(s64)size_of("+c.typename(t, e)+"))")
		writeLine(out, depth+1, "unused "+c.managedRoot(local, t))
		values[i] = c.exprAs(c.managedResultReference(t, local, e), c.object(ident(e)).Type())
	}
	for i, e := range []ast.Expr{s.Key, s.Value} {
		if values[i] == "" {
			continue
		}
		obj := c.object(ident(e))
		if s.Tok == token.DEFINE && c.managedHeapBind(obj, values[i], out, depth+1) {
			continue
		}
		op := " = "
		if s.Tok == token.DEFINE {
			op = " := "
		}
		writeLine(out, depth+1, c.expr(e)+op+values[i])
	}
	for _, e := range []ast.Expr{s.Key, s.Value} {
		if id := ident(e); id != nil {
			c.managedBinding(c.object(id), out)
		}
	}
	c.block(s.Body.List, out, depth+1, nil)
	writeLine(out, depth, "}")
	writeLine(out, depth-1, "}")
	return true
}
