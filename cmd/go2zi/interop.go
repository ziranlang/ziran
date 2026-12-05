package main

import (
	"go/ast"
	"go/token"
	"go/types"
	"io"
	"strconv"
	"strings"
)

type nativeWrapper struct {
	packagePath string
	symbol      string
	attributes  string
}

type adapters struct {
	variadic bool
	export   string
	method   string
	results  bool
}

func returnedCall(stmt ast.Stmt) *ast.CallExpr {
	if ret, ok := stmt.(*ast.ReturnStmt); ok && len(ret.Results) == 1 {
		call, _ := ast.Unparen(ret.Results[0]).(*ast.CallExpr)
		return call
	}
	return oneCall(stmt)
}

func (c *converter) forwardedArgs(call *ast.CallExpr, sig *types.Signature) bool {
	if call == nil {
		return false
	}
	if call.Ellipsis.IsValid() {
		callee, ok := c.info.TypeOf(call.Fun).(*types.Signature)
		if !ok || !callee.Variadic() || sig.Params().Len() == 0 {
			return false
		}
		if _, slice := sig.Params().At(sig.Params().Len() - 1).Type().Underlying().(*types.Slice); !slice {
			return false
		}
	}
	recv := sig.Recv()
	count := sig.Params().Len()
	if recv != nil {
		count++
	}
	if len(call.Args) != count {
		return false
	}
	for i, exp := range call.Args {
		id := ident(exp)
		if id == nil {
			return false
		}
		if recv != nil && i == 0 {
			if c.object(id) != recv {
				return false
			}
		} else {
			index := i
			if recv != nil {
				index--
			}
			if c.object(id) != sig.Params().At(index) {
				return false
			}
		}
	}
	return true
}

func (c *converter) callTarget(call *ast.CallExpr) types.Object {
	if call == nil {
		return nil
	}
	if id := ident(call.Fun); id != nil {
		return c.object(id)
	}
	return nil
}

func (c *converter) indexAdapters(m *module) {
	for _, decl := range m.file.Decls {
		fn, ok := decl.(*ast.FuncDecl)
		if !ok || fn.Body == nil {
			continue
		}
		// Explicit generated exports may use lowercase external symbols.
		if fn.Recv == nil && strings.HasPrefix(fn.Name.Name, m.guard+"_") {
			continue
		}
		obj := c.object(fn.Name)
		if c.uses[obj] != 0 {
			continue
		}
		sig := obj.Type().(*types.Signature)
		var call *ast.CallExpr
		var flattened bool
		list := fn.Body.List
		if len(list) == 1 {
			call = returnedCall(list[0])
		}
		if fn.Recv != nil && len(list) == 2 {
			call, flattened = c.flattenedResult(list)
		}
		if call != nil && call.Ellipsis.IsValid() || !c.forwardedArgs(call, sig) {
			continue
		}
		target := c.callTarget(call)
		if target == nil || c.bindings[target].module != m || !strings.HasPrefix(target.Name(), m.guard+"_") {
			continue
		}
		mapping := c.adapters[target]
		if fn.Recv != nil {
			if mapping.method != "" {
				continue
			}
			mapping.method, mapping.results = fn.Name.Name, flattened
		} else {
			if mapping.export != "" {
				continue
			}
			mapping.export = fn.Name.Name
		}
		mapping.variadic = sig.Variadic()
		c.adapters[target] = mapping
		c.skipped[fn] = true
	}
}

func (c *converter) flattenedResult(stmts []ast.Stmt) (*ast.CallExpr, bool) {
	assign, ok := stmts[0].(*ast.AssignStmt)
	if !ok || assign.Tok != token.DEFINE || len(assign.Lhs) != 1 || len(assign.Rhs) != 1 {
		return nil, false
	}
	ret, ok := stmts[1].(*ast.ReturnStmt)
	if !ok || len(ret.Results) == 0 {
		return nil, false
	}
	value := ident(assign.Lhs[0])
	if value == nil || !c.recordFields(c.info.TypeOf(value), value, ret.Results) {
		return nil, false
	}
	call, ok := ast.Unparen(assign.Rhs[0]).(*ast.CallExpr)
	return call, ok
}

func (c *converter) recordFields(t types.Type, value *ast.Ident, fields []ast.Expr) bool {
	if t == nil {
		return false
	}
	record, ok := t.Underlying().(*types.Struct)
	if !ok || record.NumFields() != len(fields) {
		return false
	}
	for i, exp := range fields {
		sel, ok := ast.Unparen(exp).(*ast.SelectorExpr)
		if !ok || !sameExpr(c, sel.X, value) || c.object(sel.Sel) != record.Field(i) {
			return false
		}
	}
	return true
}

func (c *converter) foreignSymbol(exp ast.Expr) (string, string) {
	// Explicit type arguments identify the same checked package function as
	// inferred instantiation. Do not unwrap ordinary indexing of function values.
	var base ast.Expr
	switch e := ast.Unparen(exp).(type) {
	case *ast.IndexExpr:
		base = e.X
	case *ast.IndexListExpr:
		base = e.X
	}
	if base != nil {
		id := ident(base)
		if selector, ok := ast.Unparen(base).(*ast.SelectorExpr); ok {
			id = selector.Sel
		}
		if id != nil {
			if fn, ok := c.object(id).(*types.Func); ok && fn.Type().(*types.Signature).TypeParams().Len() > 0 {
				return c.foreignSymbol(base)
			}
		}
	}
	if selector, ok := ast.Unparen(exp).(*ast.SelectorExpr); ok {
		if obj := c.object(selector.Sel); obj != nil && c.bindings[obj].module != nil {
			return "", ""
		}
	}
	if pkg, name := c.symbol(exp); pkg != "" {
		if pkg == "unsafe" {
			return "", ""
		}
		return pkg, name
	}
	sel, ok := ast.Unparen(exp).(*ast.SelectorExpr)
	if !ok {
		return "", ""
	}
	selection := c.info.Selections[sel]
	if selection == nil || selection.Kind() != types.MethodExpr || len(selection.Index()) != 1 {
		return "", ""
	}
	pkg, receiver := c.nativeReceiver(selection.Recv())
	if pkg == "" {
		return "", ""
	}
	return pkg, receiver + "." + sel.Sel.Name
}

func (c *converter) nativeReceiver(t types.Type) (string, string) {
	if types.Identical(t, types.Universe.Lookup("error").Type()) {
		return "builtin", "error"
	}
	receiver := types.Unalias(t)
	prefix := ""
	if ptr, ok := receiver.(*types.Pointer); ok {
		receiver, prefix = types.Unalias(ptr.Elem()), "*"
	}
	name, ok := receiver.(*types.Named)
	if !ok || name.Obj().Pkg() == nil || c.localPackage(name.Obj().Pkg()) {
		return "", ""
	}
	return name.Obj().Pkg().Path(), "(" + prefix + name.Obj().Name() + ")"
}

func (c *converter) detectNativeWrapper(fn *ast.FuncDecl) nativeWrapper {
	if fn.Body == nil || fn.Recv != nil {
		return nativeWrapper{}
	}
	sig := c.object(fn.Name).Type().(*types.Signature)
	stmts := fn.Body.List
	var call *ast.CallExpr
	attrs := ""
	switch len(stmts) {
	case 0:
		const note = "// Native Go imports initialize the package before this package starts."
		for _, group := range c.active.file.Comments {
			if group.Pos() <= fn.Body.Lbrace || group.End() >= fn.Body.Rbrace {
				continue
			}
			if len(group.List) == 1 && group.List[0].Text == note && len(c.active.file.Imports) == 1 {
				pkg, _ := strconv.Unquote(c.active.file.Imports[0].Path.Value)
				return nativeWrapper{packagePath: pkg, symbol: "init"}
			}
		}
	case 1:
		if ret, ok := stmts[0].(*ast.ReturnStmt); ok && len(ret.Results) == 1 {
			if c.boundCallback(ret.Results[0], sig) {
				return nativeWrapper{packagePath: "builtin", symbol: "bind"}
			}
			if value := ident(ret.Results[0]); value != nil && sig.Params().Len() == 1 && sig.Results().Len() == 1 &&
				value.Name == "Value" && c.object(value) == sig.Params().At(0) && types.Identical(sig.Params().At(0).Type(), sig.Results().At(0).Type()) {
				return nativeWrapper{packagePath: "builtin", symbol: "retain"}
			}
		}
		if native := c.detectFieldWrapper(stmts[0], sig); native.packagePath != "" {
			return native
		}
		if ret, ok := stmts[0].(*ast.ReturnStmt); ok && len(ret.Results) == 1 && sig.Params().Len() == 1 {
			if equal, ok := ast.Unparen(ret.Results[0]).(*ast.BinaryExpr); ok && equal.Op == token.EQL {
				value, nilValue := ident(equal.X), ident(equal.Y)
				if value != nil && nilValue != nil && c.object(value) == sig.Params().At(0) && c.object(nilValue) == types.Universe.Lookup("nil") {
					if _, slice := sig.Params().At(0).Type().Underlying().(*types.Slice); slice {
						return nativeWrapper{packagePath: "builtin", symbol: "is_nil"}
					}
				}
			}
		}
		call = returnedCall(stmts[0])
	case 3:
		decl, ok := stmts[0].(*ast.DeclStmt)
		if !ok {
			break
		}
		gen, ok := decl.Decl.(*ast.GenDecl)
		if !ok || gen.Tok != token.VAR || len(gen.Specs) != 1 {
			break
		}
		spec := gen.Specs[0].(*ast.ValueSpec)
		if len(spec.Values) != 0 || len(spec.Names) != 1 {
			break
		}
		value := spec.Names[0]
		assign, ok := stmts[1].(*ast.AssignStmt)
		if !ok || assign.Tok != token.ASSIGN || len(assign.Rhs) != 1 || !c.recordFields(c.object(value).Type(), value, assign.Lhs) {
			break
		}
		ret, ok := stmts[2].(*ast.ReturnStmt)
		if !ok || len(ret.Results) != 1 || !sameExpr(c, ret.Results[0], value) {
			break
		}
		call, _ = ast.Unparen(assign.Rhs[0]).(*ast.CallExpr)
		attrs = " #go_results"
	}
	if call != nil && call.Ellipsis.IsValid() {
		attrs += " #go_variadic"
	}
	if attrs == "" {
		if call == nil {
			return nativeWrapper{}
		}
		if sel, ok := ast.Unparen(call.Fun).(*ast.SelectorExpr); ok && c.info.Selections[sel] != nil && len(call.Args) == 0 {
			if recv := ident(sel.X); recv != nil && sig.Params().Len() == 1 && c.object(recv) == sig.Params().At(0) &&
				sel.Sel.Name == "Error" && types.Identical(sig.Params().At(0).Type(), types.Universe.Lookup("error").Type()) {
				return nativeWrapper{packagePath: "builtin", symbol: "error.Error"}
			}
		}
		return nativeWrapper{}
	}
	if !c.forwardedArgs(call, sig) {
		return nativeWrapper{}
	}
	pkg, name := c.foreignSymbol(call.Fun)
	if pkg != "" {
		return nativeWrapper{pkg, name, attrs}
	}
	return nativeWrapper{}
}

// zi2go's bind wrapper copies its leading captures into the wrapper's
// parameters, then forwards them before the returned procedure's arguments.
// Check both scopes and every forwarded object before recovering the binding.
func (c *converter) boundCallback(exp ast.Expr, sig *types.Signature) bool {
	literal, ok := ast.Unparen(exp).(*ast.FuncLit)
	if !ok || sig.Params().Len() < 2 || sig.Results().Len() != 1 || len(literal.Body.List) != 1 {
		return false
	}
	callback, ok := sig.Params().At(0).Type().Underlying().(*types.Signature)
	if !ok || callback.Variadic() {
		return false
	}
	tail := c.info.TypeOf(literal).(*types.Signature)
	if !types.Identical(tail, sig.Results().At(0).Type().Underlying()) || callback.Results().Len() != tail.Results().Len() {
		return false
	}
	for i := 0; i < tail.Results().Len(); i++ {
		if !types.Identical(callback.Results().At(i).Type(), tail.Results().At(i).Type()) {
			return false
		}
	}
	call := returnedCall(literal.Body.List[0])
	if call == nil || call.Ellipsis.IsValid() || c.callTarget(call) != sig.Params().At(0) || len(call.Args) != callback.Params().Len() ||
		len(call.Args) != sig.Params().Len()-1+tail.Params().Len() {
		return false
	}
	for i, arg := range call.Args {
		value := ident(arg)
		var expected *types.Var
		if i < sig.Params().Len()-1 {
			expected = sig.Params().At(i + 1)
		} else {
			expected = tail.Params().At(i - (sig.Params().Len() - 1))
		}
		if value == nil || c.object(value) != expected || !types.Identical(expected.Type(), callback.Params().At(i).Type()) {
			return false
		}
	}
	return true
}

func (c *converter) detectFieldWrapper(stmt ast.Stmt, sig *types.Signature) nativeWrapper {
	var target ast.Expr
	count := sig.Params().Len()
	switch s := stmt.(type) {
	case *ast.ReturnStmt:
		if len(s.Results) != 1 {
			return nativeWrapper{}
		}
		target = s.Results[0]
	case *ast.AssignStmt:
		if s.Tok != token.ASSIGN || len(s.Lhs) != 1 || len(s.Rhs) != 1 || count == 0 {
			return nativeWrapper{}
		}
		value := ident(s.Rhs[0])
		if value == nil || c.object(value) != sig.Params().At(count-1) {
			return nativeWrapper{}
		}
		target = s.Lhs[0]
		count--
	}
	sel, ok := ast.Unparen(target).(*ast.SelectorExpr)
	if !ok {
		return nativeWrapper{}
	}
	if count == 0 {
		pkg, name := c.symbol(sel)
		return nativeWrapper{pkg, name, " #go_field"}
	}
	selection := c.info.Selections[sel]
	if count != 1 || selection == nil || selection.Kind() != types.FieldVal || len(selection.Index()) != 1 {
		return nativeWrapper{}
	}
	value := ident(sel.X)
	if value == nil || c.object(value) != sig.Params().At(0) {
		return nativeWrapper{}
	}
	pkg, receiver := c.nativeReceiver(selection.Recv())
	return nativeWrapper{pkg, receiver + "." + sel.Sel.Name, " #go_field"}
}

func (c *converter) aliasDeclaration(s *ast.TypeSpec, out io.Writer, depth int) bool {
	pkg, symbol := c.aliasSymbol(s)
	if pkg == "" {
		return false
	}
	writeLine(out, depth, c.ref(c.object(s.Name))+" :: #type #foreign "+c.library(pkg)+" "+quote(symbol)+";")
	return true
}

func (c *converter) aliasSymbol(s *ast.TypeSpec) (string, string) {
	if !s.Assign.IsValid() {
		return "", ""
	}
	pkg, symbol := c.symbol(s.Type)
	if id := ident(s.Type); id != nil {
		switch c.object(id) {
		case types.Universe.Lookup("any"), types.Universe.Lookup("error"), types.Universe.Lookup("uintptr"):
			pkg, symbol = "builtin", id.Name
		}
	}
	return pkg, symbol
}

func (c *converter) signatureType(sig *types.Signature, node *ast.TypeSpec) string {
	if sig.Variadic() || sig.Results().Len() > 1 || sig.TypeParams().Len() > 0 {
		return c.fail(node, "procedure type has unavailable variadic, result or generic semantics")
	}
	// Keep source aliases such as the exporter's *byte spelling for *void.
	// go/types resolves *byte to *uint8 and loses that native distinction.
	syntax := ast.Unparen(node.Type).(*ast.FuncType)
	var params []string
	for _, field := range syntax.Params.List {
		typ := c.typeExpr(field.Type)
		for i := 0; i < max(1, len(field.Names)); i++ {
			params = append(params, typ)
		}
	}
	result := "void"
	if sig.Results().Len() == 1 {
		result = c.typeExpr(syntax.Results.List[0].Type)
	}
	return "#type (" + strings.Join(params, ", ") + ") -> " + result
}
