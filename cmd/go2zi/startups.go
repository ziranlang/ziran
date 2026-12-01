package main

import (
	"go/ast"
	"go/constant"
	"go/token"
	"go/types"
	"strconv"
	"strings"
)

// Restore exporter-owned startup guards as checked global initializers. Every
// guard, call, assignment and state use is checked before any code is removed.
// More complex initializer bodies require their own typed inverse.
func (c *converter) indexStartups() error {
	functions := make(map[types.Object]*ast.FuncDecl)
	guards := make(map[types.Object]*module)
	var order []types.Object
	for _, file := range c.files {
		m := c.modules[file]
		if m == nil || !m.generated {
			continue
		}
		for _, decl := range file.Decls {
			if fn, ok := decl.(*ast.FuncDecl); ok {
				obj := c.object(fn.Name)
				functions[obj] = fn
				if fn.Name.Name == m.guard+"_ziranInit" {
					guards[obj] = m
					order = append(order, obj)
				}
			}
		}
	}
	initializers := make(map[types.Object]ast.Expr)
	removed := make(map[ast.Node]bool)
	edges := make(map[types.Object][]types.Object)
	localCounts := make(map[types.Object]int)
	wrappersByGuard := make(map[types.Object]int)
	byName := make(map[string]types.Object)
	imports := make(map[types.Object][]types.Object)
	for _, obj := range order {
		byName[guards[obj].guard] = obj
	}
	for _, obj := range order {
		seen := make(map[types.Object]bool)
		for _, group := range guards[obj].file.Comments {
			for _, comment := range group.List {
				if name, ok := strings.CutPrefix(comment.Text, "// #startup_import "); ok {
					dependency := byName[name]
					if dependency == nil || seen[dependency] {
						return c.unsupported(comment, "invalid generated startup import graph")
					}
					seen[dependency] = true
					imports[obj] = append(imports[obj], dependency)
				}
			}
		}
	}
	for _, obj := range order {
		m := guards[obj]
		guard := functions[obj]
		if !c.startupSignature(guard) || len(guard.Body.List) < 4 {
			return c.unsupported(guard, "unrecognized generated module startup guard")
		}
		var state types.Object
		var stateDecl *ast.GenDecl
		globals := make(map[types.Object]int)
		uninitialized := make(map[types.Object]bool)
		for _, decl := range m.file.Decls {
			gen, ok := decl.(*ast.GenDecl)
			if !ok || gen.Tok != token.VAR {
				continue
			}
			for _, item := range gen.Specs {
				spec := item.(*ast.ValueSpec)
				for _, id := range spec.Names {
					if id.Name == "_" {
						continue
					}
					variable := c.object(id)
					if id.Name == m.guard+"_ziranInitState" {
						if state != nil || len(gen.Specs) != 1 || len(spec.Names) != 1 || len(spec.Values) != 0 || !types.Identical(variable.Type(), types.Typ[types.Uint8]) {
							return c.unsupported(spec, "unrecognized generated module startup state")
						}
						state, stateDecl = variable, gen
					} else if !strings.HasPrefix(id.Name, m.guard+"_ziran_table") {
						globals[variable] = len(globals)
						uninitialized[variable] = len(spec.Values) == 0
					}
				}
			}
		}
		body := guard.Body.List
		if state == nil || c.uses[state] != 4 || !c.startupTest(body[0], state, 2, false) || !c.startupTest(body[1], state, 1, true) ||
			!c.startupState(body[2], state, 1) || !c.startupState(body[len(body)-1], state, 2) {
			return c.unsupported(guard, "unrecognized generated module startup state transitions")
		}
		local := 0
		lastGlobal := -1
		dependencies := make(map[types.Object]bool)
		for _, stmt := range body[3 : len(body)-1] {
			call := oneCall(stmt)
			callee := c.callTarget(call)
			if call == nil || len(call.Args) != 0 || call.Ellipsis.IsValid() {
				return c.unsupported(stmt, "unrecognized generated module startup call")
			}
			if guards[callee] != nil {
				if local != 0 || callee == obj || dependencies[callee] {
					return c.unsupported(stmt, "generated startup dependencies must precede local initializers")
				}
				dependencies[callee] = true
				edges[obj] = append(edges[obj], callee)
				continue
			}
			fn := functions[callee]
			if !c.startupSignature(fn) || len(fn.Body.List) < 1 || c.uses[callee] != 1 {
				return c.unsupported(stmt, "global startup body needs a checked initializer inverse")
			}
			assignment, ok := fn.Body.List[len(fn.Body.List)-1].(*ast.AssignStmt)
			if !ok || assignment.Tok != token.ASSIGN || len(assignment.Lhs) != 1 || len(assignment.Rhs) != 1 {
				return c.unsupported(fn, "global startup body needs one checked global assignment")
			}
			if len(fn.Body.List) > 1 {
				literal := c.startupArrayLiteral(fn.Body.List)
				if literal == nil {
					return c.unsupported(fn, "global startup body needs one checked global assignment")
				}
				assignment = &ast.AssignStmt{Lhs: assignment.Lhs, Tok: token.ASSIGN, Rhs: []ast.Expr{literal}}
			}
			id := ident(assignment.Lhs[0])
			if id == nil {
				return c.unsupported(assignment, "global startup destination must be a declared global")
			}
			variable := c.object(id)
			index, exists := globals[variable]
			expected := m.guard + "_GlobalInit" + strconv.Itoa(index) + "0"
			if !exists || !uninitialized[variable] || index <= lastGlobal || initializers[variable] != nil || fn.Name.Name != expected {
				return c.unsupported(fn, "global startup identity or declaration order requires checked exporter metadata")
			}
			if !c.startupRuntime(assignment.Rhs[0]) {
				return c.unsupported(assignment, "generated global initializer needs a runtime value")
			}
			initializers[variable] = assignment.Rhs[0]
			removed[fn] = true
			lastGlobal = index
			local++
		}
		wrappers := 0
		for _, decl := range m.file.Decls {
			fn, ok := decl.(*ast.FuncDecl)
			if !ok || fn.Name.Name != "init" {
				continue
			}
			if !c.startupSignature(fn) || len(fn.Body.List) != 1 {
				return c.unsupported(fn, "unrecognized generated Go initializer")
			}
			call := oneCall(fn.Body.List[0])
			if call == nil || len(call.Args) != 0 || call.Ellipsis.IsValid() || c.callTarget(call) != obj {
				return c.unsupported(fn, "unrecognized generated Go initializer binding")
			}
			removed[fn] = true
			wrappers++
		}
		if wrappers > 1 || local == 0 && len(dependencies) == 0 {
			return c.unsupported(guard, "generated startup wrapper does not match its global initializers")
		}
		removed[stateDecl], removed[guard] = true, true
		localCounts[obj] = local
		wrappersByGuard[obj] = wrappers
	}
	for _, obj := range order {
		// Match the exporter's ordered walk to the nearest initialized modules.
		var expected []types.Object
		seen := map[types.Object]bool{obj: true}
		var walk func(types.Object)
		walk = func(dependency types.Object) {
			if seen[dependency] {
				return
			}
			seen[dependency] = true
			if localCounts[dependency] > 0 {
				expected = append(expected, dependency)
				return
			}
			for _, next := range imports[dependency] {
				walk(next)
			}
		}
		for _, dependency := range imports[obj] {
			walk(dependency)
			guards[obj].startupImports = append(guards[obj].startupImports, guards[dependency])
		}
		if !sameObjects(expected, edges[obj]) {
			return c.unsupported(functions[obj], "startup guards do not match the generated import graph")
		}
		root := true
		for _, other := range order {
			if other != obj && startupReaches(imports, other, obj, make(map[types.Object]bool)) &&
				(!startupReaches(imports, obj, other, make(map[types.Object]bool)) || guards[other].guard < guards[obj].guard) {
				root = false
			}
		}
		if root != (wrappersByGuard[obj] == 1) {
			return c.unsupported(functions[obj], "generated startup wrapper must belong to an import root")
		}
	}
	for node := range removed {
		c.skipped[node] = true
	}
	c.startups = initializers
	return nil
}

func sameObjects(a, b []types.Object) bool {
	if len(a) != len(b) {
		return false
	}
	for i := range a {
		if a[i] != b[i] {
			return false
		}
	}
	return true
}

func startupReaches(edges map[types.Object][]types.Object, from, to types.Object, seen map[types.Object]bool) bool {
	if from == to {
		return true
	}
	if seen[from] {
		return false
	}
	seen[from] = true
	for _, next := range edges[from] {
		if startupReaches(edges, next, to, seen) {
			return true
		}
	}
	return false
}

func (c *converter) startupRuntime(expression ast.Expr) bool {
	runtime := false
	ast.Inspect(expression, func(node ast.Node) bool {
		if call, ok := node.(*ast.CallExpr); ok && !c.info.Types[call.Fun].IsType() {
			runtime = true
		}
		if id, ok := node.(*ast.Ident); ok {
			obj := c.object(id)
			switch obj.(type) {
			case *types.Var, *types.Func:
				if c.packageObject(obj) {
					runtime = true
				}
			}
		}
		return !runtime
	})
	return runtime
}

func (c *converter) startupSignature(fn *ast.FuncDecl) bool {
	if fn == nil || fn.Recv != nil || fn.Body == nil {
		return false
	}
	signature, ok := c.object(fn.Name).Type().(*types.Signature)
	return ok && signature.Params().Len() == 0 && signature.Results().Len() == 0 && signature.TypeParams().Len() == 0 && !signature.Variadic()
}

func (c *converter) startupState(stmt ast.Stmt, state types.Object, value int64) bool {
	assignment, ok := stmt.(*ast.AssignStmt)
	if !ok || assignment.Tok != token.ASSIGN || len(assignment.Lhs) != 1 || len(assignment.Rhs) != 1 {
		return false
	}
	id := ident(assignment.Lhs[0])
	number, constant := intValue(c, assignment.Rhs[0])
	return id != nil && c.object(id) == state && constant && number == value
}

func (c *converter) startupTest(stmt ast.Stmt, state types.Object, value int64, panicBranch bool) bool {
	branch, ok := stmt.(*ast.IfStmt)
	if !ok || branch.Init != nil || branch.Else != nil || len(branch.Body.List) != 1 {
		return false
	}
	condition, ok := ast.Unparen(branch.Cond).(*ast.BinaryExpr)
	if !ok || condition.Op != token.EQL {
		return false
	}
	id := ident(condition.X)
	number, constantNumber := intValue(c, condition.Y)
	if id == nil || c.object(id) != state || !constantNumber || number != value {
		return false
	}
	if !panicBranch {
		ret, ok := branch.Body.List[0].(*ast.ReturnStmt)
		return ok && len(ret.Results) == 0
	}
	call := oneCall(branch.Body.List[0])
	if call == nil || len(call.Args) != 1 || call.Ellipsis.IsValid() {
		return false
	}
	builtin := ident(call.Fun)
	message := c.info.Types[call.Args[0]].Value
	return builtin != nil && c.object(builtin) == types.Universe.Lookup("panic") && message != nil && message.Kind() == constant.String && constant.StringVal(message) == "cyclic module startup"
}

func (c *converter) startupArrayLiteral(body []ast.Stmt) ast.Expr {
	decl, ok := body[0].(*ast.DeclStmt)
	if !ok {
		return nil
	}
	gen, ok := decl.Decl.(*ast.GenDecl)
	if !ok || gen.Tok != token.VAR || len(gen.Specs) != 1 {
		return nil
	}
	spec, ok := gen.Specs[0].(*ast.ValueSpec)
	if !ok || len(spec.Names) != 1 || len(spec.Values) != 0 || spec.Type == nil {
		return nil
	}
	array, ok := spec.Type.(*ast.ArrayType)
	if !ok || array.Len == nil {
		return nil
	}
	temporary := c.object(spec.Names[0])
	final, ok := body[len(body)-1].(*ast.AssignStmt)
	if !ok || len(final.Rhs) != 1 || ident(final.Rhs[0]) == nil || c.object(ident(final.Rhs[0])) != temporary {
		return nil
	}
	var elements []ast.Expr
	for position, stmt := range body[1 : len(body)-1] {
		store, ok := stmt.(*ast.AssignStmt)
		if !ok || store.Tok != token.ASSIGN || len(store.Lhs) != 1 || len(store.Rhs) != 1 {
			return nil
		}
		index, ok := store.Lhs[0].(*ast.IndexExpr)
		if !ok || ident(index.X) == nil || c.object(ident(index.X)) != temporary {
			return nil
		}
		slot, ok := index.Index.(*ast.BasicLit)
		if !ok || slot.Kind != token.INT || slot.Value != strconv.Itoa(position) {
			return nil
		}
		elements = append(elements, store.Rhs[0])
	}
	length, ok := c.info.TypeOf(spec.Type).(*types.Array)
	if !ok || length.Len() != int64(len(elements)) {
		return nil
	}
	literal := &ast.CompositeLit{Type: spec.Type, Elts: elements, Lbrace: final.Pos(), Rbrace: final.End()}
	c.info.Types[literal] = types.TypeAndValue{Type: length}
	return literal
}
