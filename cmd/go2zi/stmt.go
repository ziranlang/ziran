package main

import (
	"bytes"
	"fmt"
	"go/ast"
	"go/format"
	"go/token"
	"go/types"
	"io"
	"maps"
	"strconv"
	"strings"
)

func (c *converter) declaration(decl ast.Decl, out io.Writer, depth int) {
	line := func(s string) { writeLine(out, depth, s) }
	switch d := decl.(type) {
	case *ast.GenDecl:
		if d.Tok == token.IMPORT {
			return
		}
		for _, spec := range d.Specs {
			switch s := spec.(type) {
			case *ast.TypeSpec:
				if depth != 0 || s.TypeParams != nil {
					c.fail(s, "local or generic Go type declaration needs a checked specialization")
					return
				}
				// A native Go alias has the canonical target's identity. References
				// use that target directly; generated aliases retain exporter syntax.
				if !c.active.generated && s.Assign.IsValid() {
					continue
				}
				obj := c.object(s.Name)
				// Checked Go map identity belongs to its runtime descriptor. All
				// storage references use the handle directly, so an erased alias
				// would be unused and cannot carry that logical identity.
				if !c.active.generated && c.managed != nil && nativeMapType(obj.Type()) != nil {
					continue
				}
				if _, recovered := c.vectors[obj]; recovered {
					continue
				}
				if _, recovered := c.vectorOptions[obj]; recovered {
					continue
				}
				if _, recovered := c.results[obj]; recovered {
					continue
				}
				if _, recovered := c.multipleResults[obj]; recovered {
					continue
				}
				name := c.ref(obj)
				if typ := c.cCallbackType(obj); typ != "" {
					line(name + " :: " + typ + ";")
					line("")
					continue
				}
				if elem := c.mapOptions[obj]; elem != nil {
					c.active.stdlib["option"] = true
					line(name + " :: Option(" + c.typename(elem, s) + ");")
					line("")
					continue
				}
				if c.aliasDeclaration(s, out, depth) {
					line("")
					continue
				}
				if sig, ok := c.info.TypeOf(s.Type).(*types.Signature); ok {
					if c.managed != nil && !c.active.generated {
						line(name + " :: " + c.managedFunctionType(sig, s) + ";")
					} else {
						line(name + " :: " + c.signatureType(sig, s) + ";")
					}
				} else if members := c.enums[obj]; len(members) > 0 {
					base := c.typename(c.info.TypeOf(s.Type), s.Type)
					kind := "enum"
					if c.enumFlags[obj] {
						kind = "enum_flags"
					}
					line(name + " :: " + kind + " " + base + " {")
					for _, member := range members {
						writeLine(out, depth+1, member.name+" :: "+member.value+";")
					}
					line("}")
				} else if union := c.unions[obj]; union != nil {
					line(name + " :: union {")
					for _, field := range union.fields {
						writeLine(out, depth+1, field.name+": "+c.typename(field.typ, s)+";")
					}
					line("}")
				} else if !c.active.generated && nativeZeroStruct(obj.Type()) {
					line(name + " :: [0]u8;")
				} else if record, ok := s.Type.(*ast.StructType); ok {
					line(name + " :: struct {")
					if s.Assign.IsValid() {
						writeLine(out, depth+1, "#go_anonymous")
					}
					c.promotedMethods(obj, s)
					fieldIndex := 0
					checkedRecord := c.info.TypeOf(s.Type).Underlying().(*types.Struct)
					for _, field := range record.Fields.List {
						if len(field.Names) == 0 {
							obj := checkedRecord.Field(fieldIndex)
							writeLine(out, depth+1, c.field(obj)+": "+c.typeExpr(field.Type)+";")
							fieldIndex++
							continue
						}
						fieldIndex += len(field.Names)
						typ := c.typeExpr(field.Type)
						for _, id := range field.Names {
							fieldName := c.field(c.object(id).(*types.Var))
							if fieldName == "_" {
								c.fail(id, "blank struct fields require native layout provenance")
								return
							}
							text := fieldName + ": " + typ
							if field.Tag != nil {
								tag, err := strconv.Unquote(field.Tag.Value)
								if err != nil {
									c.fail(field.Tag, "invalid Go struct tag")
									return
								}
								text += " #go_tag " + quote(tag)
							}
							writeLine(out, depth+1, text+";")
						}
					}
					line("}")
				} else {
					line(name + " :: " + c.typeExpr(s.Type) + ";")
				}
			case *ast.ValueSpec:
				c.values(d.Tok, s, out, depth)
			}
			if depth == 0 {
				line("")
			}
		}
	case *ast.FuncDecl:
		if c.helpers[c.object(d.Name)] {
			return
		}
		c.function(d, out)
	default:
		c.fail(decl, "unrecognized Go declaration")
	}
}

func (c *converter) values(kind token.Token, s *ast.ValueSpec, out io.Writer, depth int) {
	if depth == 0 && kind == token.VAR && c.nativeStartup != nil && !c.active.generated {
		return
	}
	if kind == token.VAR && len(s.Names) > 1 && len(s.Values) > 0 {
		lhs := make([]ast.Expr, len(s.Names))
		for i, id := range s.Names {
			lhs[i] = id
		}
		if c.managedResultsBinding(lhs, s.Values, out, depth) {
			return
		}
	}
	if kind == token.VAR && len(s.Names) == 2 && len(s.Values) == 1 && c.managed != nil && !c.active.generated {
		if assertion, ok := ast.Unparen(s.Values[0]).(*ast.TypeAssertExpr); ok {
			c.managedAssertionBinding([]ast.Expr{s.Names[0], s.Names[1]}, assertion, out, depth)
			return
		}
	}
	if kind != token.CONST && len(s.Values) != 0 && len(s.Values) != len(s.Names) {
		c.fail(s, "tuple declaration requires a checked multiple-result binding")
		return
	}
	for i, id := range s.Names {
		obj := c.object(id)
		if c.managed != nil && !c.active.generated && kind == token.VAR && c.packageObject(obj) && c.managedRootWords(obj.Type()) > 0 {
			c.fail(id, "managed global %s needs per-session storage and roots", obj.Name())
			return
		}
		if c.tables[obj] != nil {
			continue
		}
		if c.active.generated && kind == token.VAR && strings.HasPrefix(id.Name, "value_") {
			if named, ok := types.Unalias(obj.Type()).(*types.Named); ok {
				if _, checked := c.vectorOptions[named.Obj()]; checked {
					c.fail(id, "checked vector lookup requires its complete bounds and result lowering")
					return
				}
			}
		}
		if depth > 0 && kind == token.VAR {
			c.retainTemporary(obj)
		}
		name := c.ref(obj)
		if c.active.generated && depth == 0 && kind == token.VAR && c.negativeZeroConstant(s) {
			writeLine(out, depth, name+" :: -0.0;")
			continue
		}
		if kind == token.CONST {
			constObj := obj.(*types.Const)
			value := constText(constObj.Val())
			if value == "" {
				c.fail(id, "Go constant %s has no supported checked value", id.Name)
				return
			}
			if b, ok := constObj.Type().(*types.Basic); !ok || b.Info()&types.IsUntyped == 0 {
				value = "cast(" + c.typename(constObj.Type(), id) + ")(" + value + ")"
			}
			writeLine(out, depth, name+" :: "+value+";")
			continue
		}
		if id.Name == "_" {
			c.fail(id, "blank variable declarations require preserving their initializer side effects")
			return
		}
		if c.active.generated && s.Type != nil && len(s.Values) == 1 && strings.HasPrefix(name, "go_capture_") && types.Identical(c.info.TypeOf(s.Values[0]), obj.Type()) {
			switch ast.Unparen(s.Values[0]).(type) {
			case *ast.Ident, *ast.SelectorExpr:
				writeLine(out, depth, name+" := "+c.exprAs(s.Values[0], obj.Type())+";")
				continue
			}
		}
		var typ string
		if len(s.Values) > i && c.simdResult(s.Values[i]) != "" {
			typ = c.simdResult(s.Values[i])
		} else if s.Type != nil {
			typ = c.typeExpr(s.Type)
		} else {
			typ = c.typename(obj.Type(), id)
		}
		if c.managed != nil && c.managed.frame != nil && c.managed.frame.heap[obj] {
			value := ""
			if initial := c.startups[obj]; initial != nil {
				value = c.exprAs(initial, obj.Type())
			} else if len(s.Values) > 0 {
				value = c.exprAs(s.Values[i], obj.Type())
			}
			if c.managedHeapBind(obj, value, out, depth) {
				continue
			}
		}
		text := name + ": " + typ
		if initial := c.startups[obj]; initial != nil {
			text += " = " + c.exprAs(initial, obj.Type())
		} else if len(s.Values) > 0 && (!c.active.generated || !c.zeroValue(s.Values[i], obj.Type())) {
			text += " = " + c.exprAs(s.Values[i], obj.Type())
		}
		writeLine(out, depth, text+";")
	}
}

func (c *converter) zeroValue(e ast.Expr, t types.Type) bool {
	switch x := ast.Unparen(e).(type) {
	case *ast.Ident:
		_, slice := t.Underlying().(*types.Slice)
		if slice && c.object(x) == types.Universe.Lookup("nil") {
			return true
		}
		basic, scalar := t.Underlying().(*types.Basic)
		return scalar && basic.Kind() == types.Bool && c.object(x) == types.Universe.Lookup("false")
	case *ast.CompositeLit:
		_, record := t.Underlying().(*types.Struct)
		return record && len(x.Elts) == 0 && types.Identical(c.info.TypeOf(x), t)
	case *ast.StarExpr:
		call, ok := ast.Unparen(x.X).(*ast.CallExpr)
		if !ok || len(call.Args) != 1 {
			return false
		}
		id := ident(call.Fun)
		return id != nil && c.object(id) == types.Universe.Lookup("new") && types.Identical(c.info.TypeOf(call.Args[0]), t)
	}
	return false
}

func (c *converter) function(d *ast.FuncDecl, out io.Writer) {
	if c.cForeignDeclaration(d, out) {
		return
	}
	obj := c.object(d.Name)
	sig := obj.Type().(*types.Signature)
	if sig.TypeParams().Len() != 0 || (sig.Results().Len() > 1 && (c.managed == nil || c.active.generated)) || d.Body == nil || d.Name.Name == "init" && (c.nativeStartup == nil || c.active.generated) {
		c.fail(d, "procedure %s needs unsupported Go variadics, type parameters, results, initializer, or native linkage", d.Name.Name)
		return
	}
	if !c.managedNamedResultsCheck(sig, d.Body) {
		return
	}
	var params []string
	if c.managed != nil {
		params = append(params, "__go_execution: *GoManagedExecution")
	}
	if d.Recv != nil {
		name := c.localName(sig.Recv())
		if name == "_" || name == "" {
			name = c.fresh("go_receiver_")
		}
		params = append(params, name+": "+c.typeExpr(d.Recv.List[0].Type))
	}
	for _, param := range d.Type.Params.List {
		typ := c.typeExpr(param.Type)
		if len(param.Names) == 0 {
			params = append(params, c.fresh("go_arg_")+": "+typ)
		}
		for _, id := range param.Names {
			name := c.localName(c.object(id))
			if name == "_" {
				name = c.fresh("go_arg_")
			}
			params = append(params, name+": "+typ)
		}
	}
	adapter := c.adapters[obj]
	if d.Recv != nil {
		recv := sig.Recv().Type()
		if pointer, ok := recv.(*types.Pointer); ok {
			recv = pointer.Elem()
		}
		if _, ok := recv.Underlying().(*types.Struct); ok {
			adapter.method = d.Name.Name
		}
	}
	if !c.active.generated && d.Recv == nil && d.Name.IsExported() && obj != c.entry {
		adapter.export = d.Name.Name
	}
	if c.managed != nil || c.dependencyPaths[c.active.file] != "" {
		// Source dependencies are implementation modules, not standalone exports.
		adapter.export = ""
		adapter.method = ""
	}
	if adapter.export != "" {
		writeLine(out, 0, "#program_export "+quote(adapter.export))
	} else if c.active.generated && c.entry != nil && !c.filePrivateDeclaration(d) {
		// The Go input already exposes this definition. Retain it even when
		// the recovered executable entry does not call it. Native targets
		// keep module-qualified names instead of claiming a C linker symbol.
		writeLine(out, 0, "#if TARGET == .GO {")
		writeLine(out, 0, "#program_export")
		writeLine(out, 0, "}")
	}
	start := c.ref(obj) + " :: (" + strings.Join(params, ", ") + ")"
	if sig.Results().Len() > 1 {
		start += " -> " + c.typename(sig.Results(), d)
	}
	if sig.Results().Len() == 1 {
		if fields := c.resultsRecord(sig.Results().At(0).Type()); fields != nil {
			start += " -> " + c.resultsSignature(fields, d)
		} else {
			start += " -> " + c.typeExpr(d.Type.Results.List[0].Type)
		}
	}
	// Managed native calls pack a capacity-carrying descriptor explicitly.
	// #go_variadic applies only to a Ziran view and generated recovery.
	if sig.Variadic() && (d.Name.IsExported() || d.Recv != nil) && (c.managed == nil || c.active.generated) || adapter.variadic {
		start += " #go_variadic"
	}
	if adapter.method != "" {
		start += " #go_method " + quote(adapter.method)
	}
	if adapter.results {
		start += " #go_results"
	}
	if c.active.generated {
		if wrapper := c.detectNativeWrapper(d); wrapper.packagePath != "" {
			writeLine(out, 0, start+wrapper.attributes+" #foreign "+c.library(wrapper.packagePath)+" "+quote(wrapper.symbol)+";\n")
			return
		}
	}
	writeLine(out, 0, start+" {")
	c.resultType = nil
	c.namedResults = nil
	if sig.Results().Len() > 1 {
		c.resultType = sig.Results()
	}
	if sig.Results().Len() == 1 {
		c.resultType = sig.Results().At(0).Type()
	}
	c.indexAutomaticUnused(d.Body)
	c.indexCheckedAddresses(d.Body)
	c.indexVectorCleanups(d.Body)
	if c.managed == nil {
		c.block(d.Body.List, out, 1, nil)
	} else {
		frame := &managedFrame{name: c.fresh("frame_layout_"), bindings: make(map[types.Object]int), heap: c.managedFindHeap(d.Body)}
		c.managed.frame = frame
		c.managed.frames = append(c.managed.frames, frame.name)
		body := positionBuffer{at: &c.position}
		if sig.Recv() != nil {
			c.managedBinding(sig.Recv(), &body)
		}
		for i := 0; i < sig.Params().Len(); i++ {
			c.managedBinding(sig.Params().At(i), &body)
		}
		if sig.Recv() != nil {
			c.managedHeapBind(sig.Recv(), c.ref(sig.Recv()), &body, 1)
		}
		for i := 0; i < sig.Params().Len(); i++ {
			obj := sig.Params().At(i)
			c.managedHeapBind(obj, c.ref(obj), &body, 1)
		}

		c.managedNamedResultsBegin(sig, d, &body)
		c.block(d.Body.List, &body, 1, nil)
		writeLine(out, 1, "if __go_execution."+frame.name+" < 0 {")
		writeLine(out, 2, fmt.Sprintf("layout := GoLayoutBegin(*__go_execution.gc.registry, %d * cast(s64)size_of(usize), cast(s64)size_of(usize))", frame.slots))
		for i := 0; i < frame.slots; i++ {
			writeLine(out, 2, fmt.Sprintf("GoLayoutPointer(*__go_execution.gc.registry, layout, %d * cast(s64)size_of(usize))", i))
		}
		writeLine(out, 2, "unused GoLayoutEnd(*__go_execution.gc.registry, layout)")
		writeLine(out, 2, "__go_execution."+frame.name+" = layout")
		writeLine(out, 1, "}")
		writeLine(out, 1, "__go_frame := GoFrameOpen(*__go_execution.gc, __go_execution."+frame.name+")")
		writeLine(out, 1, "defer GoFrameClose(*__go_execution.gc, __go_frame)")
		writePositioned(out, &body)
		c.managed.frame = nil
	}
	c.resultType = nil
	c.namedResults = nil
	writeLine(out, 0, "}\n")
	if c.managed != nil && obj == c.entry {
		if sig.Params().Len() != 0 || sig.Results().Len() == 1 && !entryScalar(sig.Results().At(0).Type()) {
			c.fail(d, "managed entry requires no parameters and no escaping managed result")
			return
		}
		ret := ""
		invoke := ""
		if sig.Results().Len() == 1 {
			ret = " -> " + c.typename(sig.Results().At(0).Type(), d)
			invoke = "return "
		}
		writeLine(out, 0, c.managed.entry+" :: ()"+ret+" {")
		writeLine(out, 1, "execution: GoManagedExecution")
		writeLine(out, 1, "GoManagedBegin(*execution)")
		writeLine(out, 1, "defer GoManagedEnd(*execution)")
		if c.nativeStartup != nil {
			for _, global := range c.nativeStartup.orderedGlobals {
				writeLine(out, 1, c.nativeModuleRef(global.module, global.allocate)+"(*execution)")
			}
			for _, init := range c.nativeStartup.calls {
				writeLine(out, 1, c.ref(init)+"(*execution)")
			}
		}
		writeLine(out, 1, invoke+c.ref(obj)+"(*execution)")
		writeLine(out, 0, "}\n")
	}
}

func (c *converter) floatHelper(d *ast.FuncDecl) bool {
	if d.Name.Name != "formatFloat" || d.Recv != nil {
		return false
	}
	var out bytes.Buffer
	if err := format.Node(&out, c.fset, d); err != nil {
		return false
	}
	if out.String() != `func formatFloat(value float64, bits int) string {
	switch {
	case math.IsNaN(value):
		return "nan"
	case math.IsInf(value, 1):
		return "inf"
	case math.IsInf(value, -1):
		return "-inf"
	}
	return strconv.FormatFloat(value, 'f', -1, bits)
}` {
		return false
	}
	sig := c.object(d.Name).Type().(*types.Signature)
	if !types.Identical(sig.Params().At(0).Type(), types.Typ[types.Float64]) ||
		!types.Identical(sig.Params().At(1).Type(), types.Typ[types.Int]) ||
		!types.Identical(sig.Results().At(0).Type(), types.Typ[types.String]) {
		return false
	}
	valid := true
	ast.Inspect(d.Body, func(n ast.Node) bool {
		if call, ok := n.(*ast.CallExpr); ok {
			pkg, name := c.symbol(call.Fun)
			if !(pkg == "math" && (name == "IsNaN" || name == "IsInf")) &&
				!(pkg == "strconv" && name == "FormatFloat") {
				valid = false
			}
		}
		return valid
	})
	return valid
}

func (c *converter) block(stmts []ast.Stmt, out io.Writer, depth int, post ast.Stmt) {
	if len(c.vectorSkipped) != 0 {
		filtered := make([]ast.Stmt, 0, len(stmts))
		for _, stmt := range stmts {
			if !c.vectorSkipped[stmt] {
				filtered = append(filtered, stmt)
			}
		}
		stmts = filtered
	}
	for i := 0; i < len(stmts) && c.err == nil; i++ {
		if c.active.generated && i+1 < len(stmts) {
			if c.inlineCheckedAddress(stmts[i]) {
				continue
			}
			if count := c.pointerIndexTemporaries(stmts[i:]); count > 0 {
				i += count - 1
				continue
			}
			if count := c.conditionalConditionTemporary(stmts[i:]); count > 0 {
				i += count - 1
				continue
			}
			if count := c.textViewTemporaries(stmts[i:]); count > 0 {
				i += count - 1
				continue
			}
			if text, count := c.resultsBinding(stmts[i:]); count > 0 {
				writeLine(out, depth, text+";")
				i += count - 1
				continue
			}
			if text, count := c.ownedAssignment(stmts[i:]); count > 0 {
				writeLine(out, depth, text+";")
				i += count - 1
				continue
			}
			if text, count := c.ownedDiscard(stmts[i:]); count > 0 {
				writeLine(out, depth, text+";")
				i += count - 1
				continue
			}
			if text, count := c.vectorSwap(stmts[i:]); count > 0 {
				writeLine(out, depth, text+";")
				i += count - 1
				continue
			}
			if count := c.ownedMoveTemporary(stmts[i:]); count > 0 {
				i += count - 1
				continue
			}
			if text, count := c.vectorOperation(stmts[i:]); count > 0 {
				writeLine(out, depth, text+";")
				i += count - 1
				continue
			}
			if count := c.vectorLookup(stmts[i:]); count > 0 {
				i += count - 1
				continue
			}
			if count := c.vectorClone(stmts[i:]); count > 0 {
				i += count - 1
				continue
			}
			if count := c.builderTemporary(stmts[i:]); count > 0 {
				i += count - 1
				continue
			}
			if count := c.vectorReserveTemporary(stmts[i:]); count > 0 {
				i += count - 1
				continue
			}
			if count := c.vectorTemporary(stmts[i:]); count > 0 {
				i += count - 1
				continue
			}
			if c.emptySliceTemporary(stmts[i], stmts[i+1:]...) {
				continue
			}
			if count := c.rangeContinue(stmts[i:], out, depth); count > 0 {
				i += count - 1
				continue
			}
			if count := c.mapTemporary(stmts[i:], out, depth); count > 0 {
				i += count - 1
				continue
			}
			if text, count := c.destinationTemporary(stmts[i:]); count > 0 {
				writeLine(out, depth, text+";")
				i += count - 1
				continue
			}
			if text, count := c.indexedMutation(stmts[i:]); count > 0 {
				writeLine(out, depth, text+";")
				i += count - 1
				continue
			}
			if text, count := c.compoundTemporary(stmts[i:]); count > 0 {
				writeLine(out, depth, text+";")
				i += count - 1
				continue
			}
			if count := c.inlineArgumentTemporaries(stmts[i:]); count > 0 {
				i += count - 1
				continue
			}
			if text, ok := c.negatedReturnTemporary(stmts[i], stmts[i+1]); ok {
				writeLine(out, depth, "return "+text+";")
				i++
				continue
			}
			if count := c.inlineExpressionTemporaries(stmts[i:]); count > 0 {
				i += count - 1
				continue
			}
			if i+2 < len(stmts) && c.shortCircuitTemporary(stmts[i], stmts[i+1], stmts[i+2]) {
				i++
				continue
			}
			if i+2 < len(stmts) && c.numericBooleanTemporary(stmts[i], stmts[i+1], stmts[i+2]) {
				i++
				continue
			}
			if i+2 < len(stmts) && c.conditionalTemporary(stmts[i], stmts[i+1], stmts[i+2]) {
				i++
				continue
			}
			if i+2 < len(stmts) {
				if text, ok := c.capturedStringSlice(stmts[i], stmts[i+1], stmts[i+2]); ok {
					writeLine(out, depth, text+";")
					i += 2
					continue
				}
				if text, ok := c.stagedMutation(stmts[i], stmts[i+1], stmts[i+2]); ok {
					writeLine(out, depth, text+";")
					i += 2
					continue
				}
			}
			if text, ok := c.mutation(stmts[i], stmts[i+1]); ok {
				writeLine(out, depth, text+";")
				i++
				continue
			}
			if text, count := c.arrayTemporary(stmts[i:]); count > 0 {
				if text != "" {
					writeLine(out, depth, text+";")
				}
				i += count - 1
				continue
			}
			if text, count := c.recordTemporary(stmts[i:]); count > 0 {
				if text != "" {
					writeLine(out, depth, text+";")
				}
				i += count - 1
				continue
			}
			if c.inlineReturnTemporary(stmts[i], stmts[i+1]) {
				continue
			}
			if c.inlineValueTemporary(stmts[i], stmts[i+1:]...) {
				continue
			}
		}
		c.statement(stmts[i], out, depth, post)
	}
}

// Empty fixed arrays become a nil Go slice capture when passed as a view.
// All three uses must belong to one complete bounded view in the next statement.
func (c *converter) emptySliceTemporary(first ast.Stmt, following ...ast.Stmt) bool {
	decl, ok := first.(*ast.DeclStmt)
	if !ok {
		return false
	}
	gen, ok := decl.Decl.(*ast.GenDecl)
	if !ok || gen.Tok != token.VAR || len(gen.Specs) != 1 {
		return false
	}
	spec := gen.Specs[0].(*ast.ValueSpec)
	if len(spec.Names) != 1 || len(spec.Values) != 0 || !strings.HasPrefix(spec.Names[0].Name, "value_") {
		return false
	}
	obj := c.object(spec.Names[0])
	slice, ok := obj.Type().(*types.Slice)
	if !ok || c.uses[obj] != 3 {
		return false
	}
	matched := false
	for _, next := range following {
		ast.Inspect(next, func(n ast.Node) bool {
			if view, ok := n.(*ast.SliceExpr); ok && sameExpr(c, view.X, spec.Names[0]) && c.fullBoundedView(view) {
				matched = true
			}
			return !matched
		})
		if matched {
			break
		}
	}
	if !matched {
		return false
	}
	// A view requires persistent storage even when its length is zero. Reuse
	// an existing visible zero array; its view is the same nil slice in Go.
	for scope := obj.Parent(); scope != nil; scope = scope.Parent() {
		for _, name := range scope.Names() {
			_, storage := obj.Parent().LookupParent(name, obj.Pos())
			if storage == nil || storage.Parent() != scope {
				continue
			}
			array, ok := storage.Type().(*types.Array)
			if _, variable := storage.(*types.Var); !variable || !ok || array.Len() != 0 || !types.Identical(array.Elem(), slice.Elem()) {
				continue
			}
			if c.emptyViews == nil {
				c.emptyViews = make(map[types.Object]string)
			}
			c.emptyViews[obj] = c.ref(storage) + "[:]"
			return true
		}
	}
	return false
}

func (c *converter) fullBoundedView(view *ast.SliceExpr) bool {
	low, ok := intValue(c, view.Low)
	return view.Slice3 && ok && low == 0 && sameExpr(c, view.High, view.Max) && c.collectionBound(view.X, view.High)
}

func generatedValue(stmt ast.Stmt) (*ast.Ident, ast.Expr) {
	id, exp := initializedValue(stmt)
	if id == nil || !strings.HasPrefix(id.Name, "value_") {
		return nil, nil
	}
	return id, exp
}

func initializedValue(stmt ast.Stmt) (*ast.Ident, ast.Expr) {
	if def, ok := stmt.(*ast.AssignStmt); ok && def.Tok == token.DEFINE && len(def.Lhs) == 1 && len(def.Rhs) == 1 {
		id := ident(def.Lhs[0])
		if id != nil {
			return id, def.Rhs[0]
		}
	}
	decl, ok := stmt.(*ast.DeclStmt)
	if !ok {
		return nil, nil
	}
	gen, ok := decl.Decl.(*ast.GenDecl)
	if !ok || gen.Tok != token.VAR || len(gen.Specs) != 1 {
		return nil, nil
	}
	spec := gen.Specs[0].(*ast.ValueSpec)
	if len(spec.Names) != 1 || len(spec.Values) != 1 {
		return nil, nil
	}
	return spec.Names[0], spec.Values[0]
}

func (c *converter) negatedReturnTemporary(first, second ast.Stmt) (string, bool) {
	value, initial := generatedValue(first)
	if value == nil || c.uses[c.object(value)] != 1 || !types.Identical(c.object(value).Type(), c.resultType) {
		return "", false
	}
	ret, ok := second.(*ast.ReturnStmt)
	if !ok || len(ret.Results) != 1 {
		return "", false
	}
	operation, ok := ast.Unparen(ret.Results[0]).(*ast.BinaryExpr)
	if !ok || operation.Op != token.SUB || !sameExpr(c, operation.Y, value) {
		return "", false
	}
	zero, constant := intValue(c, operation.X)
	if !constant || zero != 0 {
		return "", false
	}
	return "-(" + c.exprAs(initial, c.resultType) + ")", true
}

func (c *converter) stagedMutation(first, middle, last ast.Stmt) (string, bool) {
	value, init := generatedValue(middle)
	if value == nil || c.uses[c.object(value)] != 1 {
		return "", false
	}
	assign, ok := last.(*ast.AssignStmt)
	if !ok || assign.Tok != token.ASSIGN || len(assign.Rhs) != 1 {
		return "", false
	}
	rhs := assign.Rhs[0]
	for {
		cast, ok := ast.Unparen(rhs).(*ast.CallExpr)
		if !ok || len(cast.Args) != 1 || !c.info.Types[cast.Fun].IsType() {
			break
		}
		basic, scalar := c.info.TypeOf(cast).Underlying().(*types.Basic)
		if !scalar || basic.Info()&types.IsNumeric == 0 {
			return "", false
		}
		rhs = cast.Args[0]
	}
	if !sameExpr(c, rhs, value) {
		return "", false
	}
	obj := c.object(value)
	previous, bound := c.bindings[obj]
	c.bindings[obj] = binding{name: c.exprAs(init, obj.Type()), source: init}
	text, matched := c.mutation(first, assign)
	if bound {
		c.bindings[obj] = previous
	} else {
		delete(c.bindings, obj)
	}
	return text, matched
}

// The string is captured before a bound which may replace its source binding.
// Restore the complete shape, including the omitted high bound, as one slice.
func (c *converter) capturedStringSlice(first, middle, last ast.Stmt) (string, bool) {
	def, ok := first.(*ast.AssignStmt)
	if !ok || def.Tok != token.DEFINE || len(def.Lhs) != 1 || len(def.Rhs) != 1 {
		return "", false
	}
	storage := ident(def.Lhs[0])
	bound, low := generatedValue(middle)
	if storage == nil || !strings.HasPrefix(storage.Name, "value_") || bound == nil || c.uses[c.object(storage)] != 2 || c.uses[c.object(bound)] != 1 || !types.Identical(c.object(storage).Type(), types.Typ[types.String]) {
		return "", false
	}
	bind, ok := last.(*ast.AssignStmt)
	if !ok || bind.Tok != token.DEFINE || len(bind.Lhs) != 1 || ident(bind.Lhs[0]) == nil || len(bind.Rhs) != 1 {
		return "", false
	}
	slice, ok := ast.Unparen(bind.Rhs[0]).(*ast.SliceExpr)
	if !ok || slice.Slice3 || !sameExpr(c, slice.X, storage) || !sameExpr(c, slice.Low, bound) {
		return "", false
	}
	length, ok := ast.Unparen(slice.High).(*ast.CallExpr)
	if !ok || len(length.Args) != 1 || ident(length.Fun) == nil || c.object(ident(length.Fun)) != types.Universe.Lookup("len") || !sameExpr(c, length.Args[0], storage) {
		return "", false
	}
	return c.expr(bind.Lhs[0]) + " := " + c.expr(def.Rhs[0]) + "[" + c.exprAs(low, c.object(bound).Type()) + ":]", true
}

// Inline only a single-use exporter temporary evaluated first by the next
// statement. This retains callback capture and side-effect order while letting
// the checked Ziran lowering recreate its own temporaries.
func (c *converter) inlineValueTemporary(first ast.Stmt, following ...ast.Stmt) bool {
	// Later argument preludes may declare nil slice storage between a capture
	// and its use. Uninitialized exporter locals have no effects; skip only
	// those declarations, preserving the order of every initialized value.
	var second ast.Stmt
	for _, stmt := range following {
		decl, ok := stmt.(*ast.DeclStmt)
		if ok {
			gen, ok := decl.Decl.(*ast.GenDecl)
			if ok && gen.Tok == token.VAR && len(gen.Specs) == 1 {
				spec := gen.Specs[0].(*ast.ValueSpec)
				if len(spec.Names) == 1 && len(spec.Values) == 0 && strings.HasPrefix(spec.Names[0].Name, "value_") {
					continue
				}
			}
		}
		second = stmt
		break
	}
	if second == nil {
		return false
	}
	value, init := generatedValue(first)
	if value == nil || c.uses[c.object(value)] != 1 {
		return false
	}
	if _, array := c.object(value).Type().Underlying().(*types.Array); array && c.simdResult(init) == "" {
		return false
	}
	if !c.firstStatementRead(c.object(value), second) && !c.constantArgumentRead(c.object(value), second) && !c.inertArgumentRead(c.object(value), second) {
		// A plain scalar read can cross arguments that cannot write anything.
		// An effectful initializer still has to be the very first evaluation.
		if ident(init) == nil || !c.argumentRead(c.object(value), second) {
			return false
		}
	}
	c.bindings[c.object(value)] = binding{name: c.exprAs(init, c.object(value).Type()), source: init}
	return true
}

func (c *converter) inlineReturnTemporary(first, second ast.Stmt) bool {
	decl, ok := first.(*ast.DeclStmt)
	if !ok {
		return false
	}
	gen, ok := decl.Decl.(*ast.GenDecl)
	if !ok || gen.Tok != token.VAR || len(gen.Specs) != 1 {
		return false
	}
	spec := gen.Specs[0].(*ast.ValueSpec)
	if len(spec.Names) != 1 || len(spec.Values) != 1 || !strings.HasPrefix(spec.Names[0].Name, "value_") {
		return false
	}
	obj := c.object(spec.Names[0])
	if c.uses[obj] != 1 {
		return false
	}
	ret, ok := second.(*ast.ReturnStmt)
	if !ok || len(ret.Results) != 1 {
		return false
	}
	// The callee read must precede all other evaluations in the return.
	expr := ast.Unparen(ret.Results[0])
	for binary, ok := expr.(*ast.BinaryExpr); ok; binary, ok = expr.(*ast.BinaryExpr) {
		expr = ast.Unparen(binary.X)
	}
	call, ok := expr.(*ast.CallExpr)
	if !ok {
		return false
	}
	_, procedure := obj.Type().Underlying().(*types.Signature)
	callback := procedure && ident(spec.Values[0]) != nil && sameExpr(c, call.Fun, spec.Names[0])
	captured, hasCall := ast.Unparen(spec.Values[0]).(*ast.CallExpr)
	cast := hasCall && c.info.Types[call.Fun].IsType() && len(call.Args) == 1 && sameExpr(c, call.Args[0], spec.Names[0])
	if cast {
		pkg, _ := c.foreignSymbol(captured.Fun)
		cast = pkg != ""
	}
	if !callback && !cast {
		return false
	}
	c.bindings[obj] = binding{name: c.expr(spec.Values[0]), source: spec.Values[0]}
	return true
}

func (c *converter) statement(stmt ast.Stmt, out io.Writer, depth int, post ast.Stmt) {
	c.position = c.fset.Position(stmt.Pos())
	line := func(text string) { writeLine(out, depth, text) }
	switch s := stmt.(type) {
	case *ast.BlockStmt:
		if c.active.generated && c.capturedCollection(s, out, depth) {
			return
		}
		if c.active.generated && c.capturedNamedRange(s, out, depth) {
			return
		}
		if c.active.generated && c.capturedRange(s, out, depth) {
			return
		}
		line("{")
		c.block(s.List, out, depth+1, post)
		line("}")
	case *ast.AssignStmt:
		c.assignment(s, out, depth)
		if c.managed != nil && c.managed.frame != nil {
			var roots bytes.Buffer
			for _, lhs := range s.Lhs {
				c.managedBinding(c.managedAssignmentRoot(lhs), &roots)
			}
			out.Write(roots.Bytes())
		}
	case *ast.IncDecStmt:
		if c.managedMapIncDec(s, out, depth) {
			return
		}
		operator := "+="
		if s.Tok == token.DEC {
			operator = "-="
		}
		line(c.expr(s.X) + " " + operator + " 1;")
	case *ast.DeclStmt:
		c.declaration(s.Decl, out, depth)
		if c.managed != nil && c.managed.frame != nil {
			var roots bytes.Buffer
			ast.Inspect(s.Decl, func(n ast.Node) bool {
				if id, ok := n.(*ast.Ident); ok {
					if obj, ok := c.info.Defs[id].(*types.Var); ok {
						c.managedBinding(obj, &roots)
					}
				}
				return true
			})
			out.Write(roots.Bytes())
		}
	case *ast.ExprStmt:
		if call := oneCall(s); call != nil {
			if fn := ident(call.Fun); !c.active.generated && fn != nil && c.object(fn) == types.Universe.Lookup("panic") {
				line(c.nativePanic(call) + ";")
				line("unreachable;")
				return
			}
			// This is the exporter's checked unreachable statement, including
			// the guard it adds after a non-void procedure's infinite loop.
			if fn := ident(call.Fun); c.active.generated && fn != nil && c.object(fn) == types.Universe.Lookup("panic") && len(call.Args) == 1 && !call.Ellipsis.IsValid() {
				if literal, ok := call.Args[0].(*ast.BasicLit); ok && literal.Kind == token.STRING {
					if text, err := strconv.Unquote(literal.Value); err == nil && text == "unreachable" {
						line("unreachable;")
						return
					}
				}
			}
			if text, ok := c.printCall(call); ok {
				line(text + ";")
				return
			}
			if pkg, symbol := c.foreignSymbol(call.Fun); pkg != "" {
				line(c.foreignStatement(call, pkg, symbol, "") + ";")
				return
			}
		}
		text := c.expr(s.X)
		if t := c.info.TypeOf(s.X); t != nil {
			if tuple, ok := t.(*types.Tuple); !ok || tuple.Len() != 0 {
				text = "unused " + text
			}
		}
		line(text + ";")
	case *ast.ReturnStmt:
		if c.managedNamedResultsReturn(s, out, depth) {
			return
		}
		if c.managedResultsReturn(s, out, depth) {
			return
		}
		if text, ok := c.resultsReturn(s); ok {
			line(text + ";")
			return
		}
		if len(s.Results) > 1 {
			c.fail(s, "multiple result return needs a checked result record")
			return
		}
		if len(s.Results) == 0 {
			line("return;")
		} else {
			line("return " + c.exprAs(s.Results[0], c.resultType) + ";")
		}
	case *ast.BranchStmt:
		if !c.active.generated && c.nativeSwitch != nil && s.Label == nil && (s.Tok == token.BREAK || s.Tok == token.CONTINUE) {
			if s.Tok == token.CONTINUE {
				c.nativeSwitchContinue(out, depth, post)
			} else {
				line("break " + c.nativeSwitch.exit + ";")
			}
			return
		}
		if s.Tok != token.BREAK && s.Tok != token.CONTINUE {
			c.fail(s, "labeled branch, goto or fallthrough needs an equivalent checked control flow")
			return
		}
		if s.Label != nil {
			name := c.labels[c.object(s.Label)]
			if name == "" {
				c.fail(s, "branch label has no checked enclosing loop")
				return
			}
			line(s.Tok.String() + " " + name + ";")
			return
		}
		if s.Tok == token.CONTINUE && post != nil {
			c.fail(s, "continue in a Go-only loop requires the post statement in the original scope")
			return
		}
		line(s.Tok.String() + ";")
	case *ast.IfStmt:
		c.ifStatement(s, out, depth, post)
	case *ast.ForStmt:
		c.forStatement(s, out, depth)
	case *ast.LabeledStmt:
		if sw, ok := s.Stmt.(*ast.SwitchStmt); ok && !c.active.generated {
			c.nativeSwitchStatement(sw, s.Label, out, depth, post)
			return
		}
		if sw, ok := s.Stmt.(*ast.TypeSwitchStmt); ok && !c.active.generated {
			c.nativeTypeSwitchStatement(sw, s.Label, out, depth, post)
			return
		}
		if loop, ok := s.Stmt.(*ast.RangeStmt); ok && !c.active.generated {
			if basic, ok := c.info.TypeOf(loop.X).Underlying().(*types.Basic); ok && basic.Info()&types.IsInteger != 0 {
				defer c.enterLoop(nil)()
				c.nativeIntegerRange(loop, s.Label, out, depth)
				return
			}
			if m := nativeMapType(c.info.TypeOf(loop.X)); m != nil {
				defer c.enterLoop(nil)()
				c.managedMapRange(loop, m, s.Label, out, depth)
				return
			}
		}
		if !c.active.generated || !c.labeledLoop(s, out, depth) {
			c.fail(s, "labeled Go loop needs a recognized checked range or named condition")
		}
	case *ast.RangeStmt:
		c.rangeStatement(s, out, depth)
	case *ast.SwitchStmt:
		c.switchStatement(s, out, depth, post)
	case *ast.TypeSwitchStmt:
		if c.active.generated {
			c.fail(s, "Go statement %T has no supported checked lowering", stmt)
			return
		}
		c.nativeTypeSwitchStatement(s, nil, out, depth, post)
	case *ast.DeferStmt:
		if pkg, symbol := c.foreignSymbol(s.Call.Fun); pkg != "" {
			line(c.foreignStatement(s.Call, pkg, symbol, " #go_defer") + ";")
			return
		}
		c.fail(s, "deferred local procedure needs a typed Go callback")
	case *ast.EmptyStmt:
	default:
		c.fail(s, "Go statement %T has no supported checked lowering", stmt)
	}
}

// The exporter captures inclusive bounds and checks the final iteration
// before incrementing the cursor. Recover the range as a single checked loop.
func (c *converter) capturedRange(block *ast.BlockStmt, out io.Writer, depth int) bool {
	if len(block.List) != 4 {
		return false
	}
	bound := func(stmt ast.Stmt, prefix string) (*ast.Ident, ast.Expr) {
		decl, ok := stmt.(*ast.DeclStmt)
		if !ok {
			return nil, nil
		}
		gen, ok := decl.Decl.(*ast.GenDecl)
		if !ok || gen.Tok != token.VAR || len(gen.Specs) != 1 {
			return nil, nil
		}
		spec := gen.Specs[0].(*ast.ValueSpec)
		if len(spec.Names) != 1 || len(spec.Values) != 1 || !strings.HasPrefix(spec.Names[0].Name, prefix) || c.uses[c.object(spec.Names[0])] != 2 {
			return nil, nil
		}
		return spec.Names[0], spec.Values[0]
	}
	first, low := bound(block.List[0], "range_first_")
	last, high := bound(block.List[1], "range_last_")
	if first == nil || last == nil {
		return false
	}
	define := func(stmt ast.Stmt) (*ast.Ident, ast.Expr) {
		s, ok := stmt.(*ast.AssignStmt)
		if !ok || s.Tok != token.DEFINE || len(s.Lhs) != 1 || len(s.Rhs) != 1 {
			return nil, nil
		}
		return ident(s.Lhs[0]), ast.Unparen(s.Rhs[0])
	}
	cursor, initial := define(block.List[2])
	if cursor == nil || !strings.HasPrefix(cursor.Name, "range_cursor_") || !sameExpr(c, initial, first) || c.uses[c.object(cursor)] != 5 {
		return false
	}
	loop, ok := block.List[3].(*ast.ForStmt)
	if !ok || loop.Init != nil || loop.Post != nil || len(loop.Body.List) < 4 {
		return false
	}
	compare := func(expr ast.Expr, op token.Token, x, y *ast.Ident) bool {
		b, ok := ast.Unparen(expr).(*ast.BinaryExpr)
		return ok && b.Op == op && sameExpr(c, b.X, x) && sameExpr(c, b.Y, y)
	}
	if !compare(loop.Cond, token.LEQ, cursor, last) {
		return false
	}
	body := loop.Body.List
	item, itemValue := define(body[0])
	index, indexValue := define(body[1])
	if item == nil || !sameExpr(c, itemValue, cursor) || index == nil || index.Name != "it_index" || !compare(indexValue, token.SUB, cursor, first) {
		return false
	}
	exit, ok := body[len(body)-2].(*ast.IfStmt)
	if !ok || exit.Init != nil || exit.Else != nil || len(exit.Body.List) != 1 || !compare(exit.Cond, token.EQL, cursor, last) {
		return false
	}
	stop, ok := exit.Body.List[0].(*ast.BranchStmt)
	step, stepped := body[len(body)-1].(*ast.IncDecStmt)
	if !ok || stop.Tok != token.BREAK || stop.Label != nil || !stepped || step.Tok != token.INC || !sameExpr(c, step.X, cursor) {
		return false
	}
	defer c.enterLoop(nil)()
	writeLine(out, depth, c.loopPrefix(loop.For)+"for "+c.expr(item)+": "+c.expr(low)+".."+c.expr(high)+" {")
	c.block(body[2:len(body)-2], out, depth+1, nil)
	writeLine(out, depth, "}")
	return true
}

func (c *converter) assignment(s *ast.AssignStmt, out io.Writer, depth int) {
	if c.managedMapAssignment(s, out, depth) {
		return
	}
	if c.nativeScalarAssignment(s, out, depth) {
		return
	}
	if c.managedResultsBinding(s.Lhs, s.Rhs, out, depth) {
		return
	}
	if len(s.Lhs) == 2 && len(s.Rhs) == 1 {
		if assertion, ok := ast.Unparen(s.Rhs[0]).(*ast.TypeAssertExpr); ok && c.managed != nil && !c.active.generated {
			c.managedAssertionBinding(s.Lhs, assertion, out, depth)
			return
		}
	}
	if c.bindMethodValue(s, out, depth) {
		return
	}
	if len(s.Lhs) != 1 || len(s.Rhs) != 1 {
		c.fail(s, "multiple assignment requires preserving Go's simultaneous evaluation")
		return
	}
	lhs, rhs := s.Lhs[0], s.Rhs[0]
	if s.Tok == token.DEFINE {
		if id := ident(lhs); id != nil {
			c.retainTemporary(c.object(id))
		}
	}
	if id := ident(lhs); id != nil && id.Name == "_" {
		if c.active.generated && c.autoUnused[s] {
			return
		}
		writeLine(out, depth, "unused "+c.expr(rhs)+";")
		return
	}
	if index, ok := ast.Unparen(lhs).(*ast.IndexExpr); ok {
		if _, ok := c.info.TypeOf(index.X).Underlying().(*types.Map); ok {
			c.fail(s, "native map write needs a checked nil-map panic contract")
			return
		}
	}
	if s.Tok == token.DEFINE && c.managed != nil && c.managed.frame != nil {
		if id := ident(lhs); id != nil && c.managed.frame.heap[c.object(id)] {
			if c.managedHeapBind(c.object(id), c.exprAs(rhs, c.info.TypeOf(lhs)), out, depth) {
				return
			}
		}
	}
	if s.Tok == token.DEFINE && (!c.active.generated || c.ownedTextType(c.info.TypeOf(lhs))) {
		typ := c.typename(c.info.TypeOf(lhs), lhs)
		if c.active.generated {
			typ = c.ownedTextInitializerType(rhs, c.info.TypeOf(lhs))
		}
		var value string
		if c.managed != nil {
			value = c.exprAs(rhs, c.info.TypeOf(lhs))
		} else {
			value = c.expr(rhs)
		}
		writeLine(out, depth, c.expr(lhs)+": "+typ+" = "+value+";")
		return
	}
	if s.Tok == token.AND_NOT_ASSIGN {
		c.fail(s, "Go &^= needs a checked bit-clear assignment")
		return
	}
	var value string
	if c.managed != nil && s.Tok == token.ASSIGN {
		value = c.exprAs(rhs, c.info.TypeOf(lhs))
	} else if s.Tok == token.SHL_ASSIGN || s.Tok == token.SHR_ASSIGN {
		op := map[token.Token]token.Token{token.SHL_ASSIGN: token.SHL, token.SHR_ASSIGN: token.SHR}[s.Tok]
		value = c.binaryOperand(c.checkedShift(&ast.BinaryExpr{X: lhs, Op: op, Y: rhs}), op)
	} else {
		value = c.expr(rhs)
	}
	writeLine(out, depth, c.expr(lhs)+" "+s.Tok.String()+" "+value+";")
}

func (c *converter) ifStatement(s *ast.IfStmt, out io.Writer, depth int, post ast.Stmt) {
	if s.Init != nil {
		writeLine(out, depth, "{")
		c.statement(s.Init, out, depth+1, post)
		clone := *s
		clone.Init = nil
		c.ifStatement(&clone, out, depth+1, post)
		writeLine(out, depth, "}")
		return
	}
	writeLine(out, depth, "if "+c.expr(s.Cond)+" {")
	c.block(s.Body.List, out, depth+1, post)
	switch other := s.Else.(type) {
	case nil:
		writeLine(out, depth, "}")
	case *ast.BlockStmt:
		writeLine(out, depth, "} else {")
		c.block(other.List, out, depth+1, post)
		writeLine(out, depth, "}")
	case *ast.IfStmt:
		var nested bytes.Buffer
		c.ifStatement(other, &nested, depth, post)
		writeLine(out, depth, "} else "+strings.TrimLeft(nested.String(), " "))
	}
}

func (c *converter) forStatement(s *ast.ForStmt, out io.Writer, depth int) {
	defer c.enterLoop(nil)()
	prefix := c.loopPrefix(s.For)
	if c.active.generated && c.namedWhile(s, nil, out, depth) {
		return
	}
	if c.active.generated && c.numericLoop(s, out, depth, prefix) {
		return
	}
	if prefix != "" {
		c.fail(s, "exported parallel loop needs a recognized checked range")
		return
	}
	if s.Init != nil && c.managed != nil && !c.active.generated {
		if init, ok := s.Init.(*ast.AssignStmt); ok && init.Tok == token.DEFINE {
			for _, lhs := range init.Lhs {
				if id := ident(lhs); id != nil && c.managed.frame.heap[c.object(id)] {
					c.fail(id, "captured or address-taken for-clause variable %s needs per-iteration cell transitions", id.Name)
					return
				}
			}
		}
	}
	if s.Init != nil {
		writeLine(out, depth, "{")
		c.statement(s.Init, out, depth+1, nil)
		clone := *s
		clone.Init = nil
		c.forStatement(&clone, out, depth+1)
		writeLine(out, depth, "}")
		return
	}
	if c.active.generated && s.Cond == nil && s.Post == nil {
		if condition, count := c.loopCondition(s.Body.List); count > 0 {
			writeLine(out, depth, "while "+condition+" {")
			c.block(s.Body.List[count:], out, depth+1, nil)
			writeLine(out, depth, "}")
			return
		}
	}
	cond := "true"
	if s.Cond != nil {
		cond = c.expr(s.Cond)
	}
	writeLine(out, depth, "while "+cond+" {")
	if s.Post == nil {
		c.block(s.Body.List, out, depth+1, nil)
	} else {
		writeLine(out, depth+1, "{")
		c.block(s.Body.List, out, depth+2, s.Post)
		writeLine(out, depth+1, "}")
		c.statement(s.Post, out, depth+1, nil)
	}
	writeLine(out, depth, "}")
}

func (c *converter) loopPrefix(pos token.Pos) string {
	if c.active.generated {
		line := c.fset.Position(pos).Line
		for _, group := range c.active.file.Comments {
			if c.fset.Position(group.End()).Line == line-1 && len(group.List) == 1 &&
				group.List[0].Text == "// ziran: #parallel region downgraded to serial" {
				return "#parallel "
			}
		}
	}
	return ""
}

func (c *converter) numericLoop(s *ast.ForStmt, out io.Writer, depth int, prefix string) bool {
	init, ok := s.Init.(*ast.AssignStmt)
	if !ok || init.Tok != token.DEFINE || len(init.Lhs) != 1 || len(init.Rhs) != 1 {
		return false
	}
	start, ok := ast.Unparen(init.Rhs[0]).(*ast.CallExpr)
	if !ok || len(start.Args) != 1 || c.info.TypeOf(start.Fun) != types.Typ[types.Int64] {
		return false
	}
	counter := ident(init.Lhs[0])
	if counter == nil {
		return false
	}
	step, ok := s.Post.(*ast.IncDecStmt)
	if !ok || step.Tok != token.INC || !sameExpr(c, step.X, counter) {
		return false
	}
	cond, ok := ast.Unparen(s.Cond).(*ast.BinaryExpr)
	if !ok || !sameExpr(c, cond.X, counter) {
		return false
	}
	if cond.Op == token.LSS && len(s.Body.List) > 0 {
		zero, ok := intValue(c, start.Args[0])
		if !ok || zero != 0 {
			return false
		}
		def, ok := s.Body.List[0].(*ast.AssignStmt)
		if !ok || def.Tok != token.DEFINE || len(def.Lhs) != 1 || len(def.Rhs) != 1 {
			return false
		}
		index, ok := ast.Unparen(def.Rhs[0]).(*ast.IndexExpr)
		if !ok || !sameExpr(c, index.Index, counter) {
			return false
		}
		collection := index.X
		vector := false
		if owner := c.vectorData(collection); owner != nil {
			count, ok := ast.Unparen(cond.Y).(*ast.SelectorExpr)
			if ident(owner) == nil || !ok || count.Sel.Name != "Count" || !sameExpr(c, count.X, owner) {
				return false
			}
			collection = owner
			vector = true
		} else if ident(collection) == nil || !c.collectionBound(collection, cond.Y) {
			return false
		}
		item := c.expr(def.Lhs[0])
		if c.uses[c.object(counter)] > 3 && !(vector && counter.Name == "it_index") {
			item += ", " + c.expr(counter)
		}
		writeLine(out, depth, prefix+"for "+item+": "+c.expr(collection)+" {")
		c.block(s.Body.List[1:], out, depth+1, nil)
		writeLine(out, depth, "}")
		return true
	}
	if cond.Op != token.LEQ {
		return false
	}
	if _, ok := intValue(c, cond.Y); !ok {
		return false
	}
	body := s.Body.List
	if len(body) > 0 {
		index, source := rangeDefinition(body[0])
		zero, constant := intValue(c, start.Args[0])
		if index != nil && index.Name == "it_index" && constant && zero == 0 && sameExpr(c, source, counter) {
			c.bindings[c.object(index)] = binding{name: "it_index"}
			body = body[1:]
		}
	}
	writeLine(out, depth, prefix+"for "+c.expr(counter)+": "+c.expr(start.Args[0])+".."+c.expr(cond.Y)+" {")
	c.block(body, out, depth+1, nil)
	writeLine(out, depth, "}")
	return true
}

func (c *converter) collectionBound(storage, bound ast.Expr) bool {
	if array, ok := c.info.TypeOf(storage).Underlying().(*types.Array); ok {
		n, ok := intValue(c, bound)
		return ok && n == array.Len()
	}
	cast, ok := ast.Unparen(bound).(*ast.CallExpr)
	if !ok || len(cast.Args) != 1 || c.info.TypeOf(cast.Fun) != types.Typ[types.Int64] {
		return false
	}
	length, ok := ast.Unparen(cast.Args[0]).(*ast.CallExpr)
	if !ok || len(length.Args) != 1 {
		return false
	}
	id := ident(length.Fun)
	return id != nil && c.object(id) == types.Universe.Lookup("len") && sameExpr(c, length.Args[0], storage)
}

func (c *converter) rangeStatement(s *ast.RangeStmt, out io.Writer, depth int) {
	defer c.enterLoop(nil)()
	if c.nativeRange(s, out, depth) {
		return
	}
	_, isArray := c.info.TypeOf(s.X).Underlying().(*types.Array)
	_, isSlice := c.info.TypeOf(s.X).Underlying().(*types.Slice)
	if !isSlice && !isArray || s.Tok != token.DEFINE || s.Value == nil || ident(s.Value) == nil || ident(s.Value).Name == "_" {
		c.fail(s, "range needs supported array or slice value bindings")
		return
	}
	source := c.expr(s.X)
	if isArray && !c.active.generated {
		// Go copies an array operand once before iteration. Ziran collection
		// loops read their operand's storage, so give them the copied value.
		snapshot := c.fresh("go_range_snapshot_")
		writeLine(out, depth, snapshot+" := "+source)
		source = snapshot
	}
	name := c.expr(s.Value)
	if key := ident(s.Key); key != nil && key.Name != "_" {
		name += ", " + c.expr(key)
	}
	writeLine(out, depth, c.loopPrefix(s.For)+"for "+name+": "+source+" {")
	c.block(s.Body.List, out, depth+1, nil)
	writeLine(out, depth, "}")
}

func (c *converter) switchStatement(s *ast.SwitchStmt, out io.Writer, depth int, post ast.Stmt) {
	if !c.active.generated {
		c.nativeSwitchStatement(s, nil, out, depth, post)
		return
	}
	if s.Init != nil || s.Tag == nil {
		c.fail(s, "switch initializer or tagless switch requires checked control flow")
		return
	}
	writeLine(out, depth, "if "+c.expr(s.Tag)+" == {")
	for _, stmt := range s.Body.List {
		clause := stmt.(*ast.CaseClause)
		if len(clause.List) > 1 {
			c.fail(clause, "Go multi-label case requires checked alternatives")
			return
		}
		text := "case"
		if len(clause.List) == 1 {
			text += " " + c.expr(clause.List[0])
		}
		writeLine(out, depth+1, text+";")
		body := clause.Body
		if len(body) > 0 {
			if branch, ok := body[len(body)-1].(*ast.BranchStmt); ok && branch.Tok == token.BREAK && branch.Label == nil {
				body = body[:len(body)-1]
			}
		}
		c.block(body, out, depth+2, post)
	}
	writeLine(out, depth, "}")
}

func (c *converter) mutation(first, second ast.Stmt) (string, bool) {
	def, ok := first.(*ast.AssignStmt)
	if !ok || def.Tok != token.DEFINE || len(def.Lhs) != 1 || len(def.Rhs) != 1 {
		return "", false
	}
	id := ident(def.Lhs[0])
	if id == nil || !strings.HasPrefix(id.Name, "value_") || c.uses[c.object(id)] != 1 {
		return "", false
	}
	address, ok := ast.Unparen(def.Rhs[0]).(*ast.UnaryExpr)
	if !ok || address.Op != token.AND {
		return "", false
	}
	assign, ok := second.(*ast.AssignStmt)
	if !ok {
		if update, ok := second.(*ast.IncDecStmt); ok {
			if lhs, ok := ast.Unparen(update.X).(*ast.StarExpr); ok && sameExpr(c, lhs.X, id) {
				op := "+="
				if update.Tok == token.DEC {
					op = "-="
				}
				return c.expr(address.X) + " " + op + " 1", true
			}
		}
		return "", false
	}
	if len(assign.Lhs) != 1 || len(assign.Rhs) != 1 {
		return "", false
	}
	lhs, ok := ast.Unparen(assign.Lhs[0]).(*ast.StarExpr)
	if !ok || !sameExpr(c, lhs.X, id) {
		return "", false
	}
	return c.expr(address.X) + " " + assign.Tok.String() + " " + c.expr(assign.Rhs[0]), true
}

func (c *converter) arrayTemporary(stmts []ast.Stmt) (string, int) {
	decl, ok := stmts[0].(*ast.DeclStmt)
	if !ok {
		return "", 0
	}
	gen, ok := decl.Decl.(*ast.GenDecl)
	if !ok || gen.Tok != token.VAR || len(gen.Specs) != 1 {
		return "", 0
	}
	spec := gen.Specs[0].(*ast.ValueSpec)
	if len(spec.Names) != 1 || len(spec.Values) != 0 || !strings.HasPrefix(spec.Names[0].Name, "value_") {
		return "", 0
	}
	obj := c.object(spec.Names[0])
	a, ok := obj.Type().(*types.Array)
	if !ok || a.Len() > int64(len(stmts)-2) || int64(c.uses[obj]) != a.Len()+1 {
		return "", 0
	}
	values := make([]ast.Expr, a.Len())
	at := 1
	for i := range values {
		if at >= len(stmts) {
			return "", 0
		}
		// Nested array elements may have an effectful initializer staged
		// immediately before their store. Keep the whole construction so
		// those initializers stay in element order and run exactly once.
		staged, initial := generatedValue(stmts[at])
		if staged != nil {
			if c.uses[c.object(staged)] != 1 || !types.Identical(c.object(staged).Type(), a.Elem()) {
				return "", 0
			}
			at++
			if at >= len(stmts) {
				return "", 0
			}
		}
		assign, ok := stmts[at].(*ast.AssignStmt)
		if !ok || assign.Tok != token.ASSIGN || len(assign.Lhs) != 1 || len(assign.Rhs) != 1 {
			return "", 0
		}
		index, ok := ast.Unparen(assign.Lhs[0]).(*ast.IndexExpr)
		if !ok || !sameExpr(c, index.X, spec.Names[0]) {
			return "", 0
		}
		pos, ok := intValue(c, index.Index)
		if !ok || pos != int64(i) {
			return "", 0
		}
		values[i] = assign.Rhs[0]
		if staged != nil {
			if !sameExpr(c, assign.Rhs[0], staged) {
				return "", 0
			}
			values[i] = initial
		}
		at++
	}
	if at >= len(stmts) {
		return "", 0
	}
	elementType := c.typename(a.Elem(), spec)
	pointerElement := strings.HasPrefix(elementType, "*")
	prefix := ""
	if ret, ok := stmts[at].(*ast.ReturnStmt); ok && len(ret.Results) == 1 && sameExpr(c, ret.Results[0], spec.Names[0]) {
		if pointerElement {
			return "", 0
		}
		prefix = "return "
	} else {
		def, ok := stmts[at].(*ast.AssignStmt)
		if !ok || def.Tok != token.DEFINE || len(def.Lhs) != 1 || len(def.Rhs) != 1 || !sameExpr(c, def.Rhs[0], spec.Names[0]) {
			if !pointerElement && c.firstStatementRead(obj, stmts[at]) {
				c.bindings[obj] = binding{name: elementType + ".[" + strings.Join(c.argsAs(values, a.Elem()), ", ") + "]"}
				return "", at
			}
			return "", 0
		}
		prefix = c.expr(def.Lhs[0]) + " := "
		if pointerElement {
			prefix = c.expr(def.Lhs[0]) + ": " + c.typename(a, spec) + " = "
			elementType = ""
		}
	}
	return prefix + elementType + ".[" + strings.Join(c.argsAs(values, a.Elem()), ", ") + "]", at + 1
}

// Record literals with array-valued fields are emitted through a fresh zeroed
// destination. Only consume a complete, single-use construction and its read;
// field writes and staged field values must occur in their original order.
func (c *converter) recordTemporary(stmts []ast.Stmt) (string, int) {
	value, zero := generatedValue(stmts[0])
	if value == nil {
		return "", 0
	}
	obj := c.object(value)
	record, ok := obj.Type().Underlying().(*types.Struct)
	if !ok || record.NumFields() == 0 || !c.zeroValue(zero, obj.Type()) {
		return "", 0
	}
	previous := maps.Clone(c.bindings)
	matched := false
	defer func() {
		if !matched {
			c.bindings = previous
		}
	}()
	// Omitted fields keep the zero destination, so a leading run of distinct
	// field stores is a literal naming only those fields.
	seen := make(map[*types.Var]bool)
	var members []*types.Var
	var values []ast.Expr
	index := 1
	for index < len(stmts) && len(members) < record.NumFields() {
		at := index
		staged, initial := generatedValue(stmts[at])
		if staged != nil {
			if c.uses[c.object(staged)] != 1 {
				break
			}
			at++
			if at >= len(stmts) {
				break
			}
		} else if _, declaration := stmts[at].(*ast.DeclStmt); declaration {
			// An array-valued field is built before its store. Its fresh record
			// destination has no address effects; use that proven local address
			// as the context for the existing complete-array recovery.
			for end := at + 1; end < len(stmts); end++ {
				store, ok := stmts[end].(*ast.AssignStmt)
				if !ok || store.Tok != token.ASSIGN || len(store.Lhs) != 1 || len(store.Rhs) != 1 {
					continue
				}
				field, ok := ast.Unparen(store.Lhs[0]).(*ast.SelectorExpr)
				if !ok || !sameExpr(c, field.X, value) {
					continue
				}
				sequence := append([]ast.Stmt(nil), stmts[at:end]...)
				sequence = append(sequence, &ast.AssignStmt{Lhs: []ast.Expr{value}, Tok: token.ASSIGN, Rhs: store.Rhs})
				if text, count := c.arrayTemporary(sequence); text == "" && count == end-at {
					at = end
				}
				break
			}
		}
		assign, ok := stmts[at].(*ast.AssignStmt)
		if !ok || assign.Tok != token.ASSIGN || len(assign.Lhs) != 1 || len(assign.Rhs) != 1 {
			break
		}
		field, ok := ast.Unparen(assign.Lhs[0]).(*ast.SelectorExpr)
		if !ok || !sameExpr(c, field.X, value) {
			break
		}
		selection := c.info.Selections[field]
		if selection == nil || selection.Kind() != types.FieldVal || len(selection.Index()) != 1 {
			return "", 0
		}
		member, ok := selection.Obj().(*types.Var)
		if !ok || seen[member] {
			return "", 0
		}
		seen[member] = true
		rhs := assign.Rhs[0]
		if staged != nil {
			if !sameExpr(c, rhs, staged) || !types.Identical(c.object(staged).Type(), member.Type()) {
				return "", 0
			}
			rhs = initial
		}
		members = append(members, member)
		values = append(values, rhs)
		index = at + 1
	}
	if len(members) == 0 || c.uses[obj] != len(members)+1 || index >= len(stmts) {
		return "", 0
	}
	fields := make([]string, len(members))
	for i, member := range members {
		fields[i] = c.field(member) + " = " + c.expr(values[i])
	}
	literal := c.typename(obj.Type(), value) + ".{" + strings.Join(fields, ", ") + "}"
	prefix := "return "
	if ret, ok := stmts[index].(*ast.ReturnStmt); !ok || len(ret.Results) != 1 || !sameExpr(c, ret.Results[0], value) {
		def, ok := stmts[index].(*ast.AssignStmt)
		if !ok || def.Tok != token.DEFINE || len(def.Lhs) != 1 || len(def.Rhs) != 1 || ident(def.Lhs[0]) == nil || c.info.Defs[ident(def.Lhs[0])] == nil || !sameExpr(c, def.Rhs[0], value) {
			if !c.firstStatementRead(obj, stmts[index]) {
				return "", 0
			}
			c.bindings[obj] = binding{name: literal}
			matched = true
			return "", index
		}
		prefix = c.expr(def.Lhs[0]) + " := "
	}
	matched = true
	return prefix + literal, index + 1
}
