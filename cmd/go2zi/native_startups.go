package main

import (
	"fmt"
	"go/ast"
	"go/token"
	"go/types"
	"sort"
	"strings"
)

type nativeGlobal struct {
	field, allocate, project string
	object                   *types.Var
	module                   *module
}
type nativeStartup struct {
	globals        map[types.Object]*nativeGlobal
	orderedGlobals []*nativeGlobal
	calls          []types.Object
}

func (c *converter) nativeNeedsStartup() bool {
	for _, file := range c.files {
		if m := c.modules[file]; m == nil || m.generated {
			continue
		}
		for _, decl := range file.Decls {
			if fn, ok := decl.(*ast.FuncDecl); ok && fn.Name.Name == "init" {
				return true
			}
			gen, ok := decl.(*ast.GenDecl)
			if !ok || gen.Tok != token.VAR {
				continue
			}
			for _, item := range gen.Specs {
				spec := item.(*ast.ValueSpec)
				for _, name := range spec.Names {
					switch c.object(name).Type().Underlying().(type) {
					case *types.Interface, *types.Signature:
						return true
					}
				}
				for _, value := range spec.Values {
					if !c.nativeStaticInitializer(value) {
						return true
					}
				}
			}
		}
	}
	return false
}

// Constants and recursively constant value literals need no runtime startup.
// Their existing unmanaged exports remain ordinary native bindings.
func (c *converter) nativeStaticInitializer(value ast.Expr) bool {
	tv := c.info.Types[value]
	if tv.Value != nil || tv.IsNil() {
		return true
	}
	literal, ok := ast.Unparen(value).(*ast.CompositeLit)
	if !ok {
		return false
	}
	switch c.info.TypeOf(literal).Underlying().(type) {
	case *types.Array, *types.Struct:
	default:
		return false
	}
	for _, element := range literal.Elts {
		if pair, ok := element.(*ast.KeyValueExpr); ok {
			element = pair.Value
		}
		if !c.nativeStaticInitializer(element) {
			return false
		}
	}
	return true
}

func (c *converter) nativeModuleRef(owner *module, name string) string {
	if owner != c.active {
		return c.importAlias(owner) + "." + name
	}
	return name
}

func (c *converter) prepareNativeStartup() {
	if c.managed == nil {
		return
	}
	state := &nativeStartup{globals: make(map[types.Object]*nativeGlobal)}
	c.nativeStartup = state
	if c.managed.cells == nil {
		c.managed.cells = make(map[types.Object]bool)
	}
	owners := make(map[types.Object]*module)
	packageFiles := make(map[*types.Package][]*ast.File)
	if c.dependencies != nil {
		for pkg := range c.dependencies.files {
			packageFiles[pkg] = []*ast.File{}
		}
	}
	for _, file := range c.files {
		m := c.modules[file]
		if m == nil || m.generated {
			continue
		}
		pkg := c.pkg
		if dependency := c.dependencyPackages[file]; dependency != nil {
			pkg = dependency
		}
		packageFiles[pkg] = append(packageFiles[pkg], file)
		for _, decl := range file.Decls {
			if fn, ok := decl.(*ast.FuncDecl); ok {
				obj := c.object(fn.Name)
				owners[obj] = m
				if fn.Name.Name == "init" {
					bind := c.bindings[obj]
					bind.name = c.fresh("go_native_initializer_")
					c.bindings[obj] = bind
				}
				continue
			}
			gen, ok := decl.(*ast.GenDecl)
			if !ok || gen.Tok != token.VAR {
				continue
			}
			for _, item := range gen.Specs {
				for _, id := range item.(*ast.ValueSpec).Names {
					obj := c.object(id).(*types.Var)
					owners[obj] = m
					if id.Name == "_" {
						continue
					}
					if c.sizes.Sizeof(obj.Type()) == 0 {
						c.fail(id, "native global %s requires nonzero traced storage", id.Name)
						return
					}
					g := &nativeGlobal{field: c.fresh("native_global_"), allocate: c.fresh("GoNativeGlobalAllocate_"), project: c.fresh("GoNativeGlobalAddress_"), object: obj, module: m}
					state.globals[obj] = g
					state.orderedGlobals = append(state.orderedGlobals, g)
					c.managed.cells[obj] = true
				}
			}
		}
	}
	// Go initializes the first ready package in import-path order, rather than
	// doing a depth-first traversal that can reorder independent packages.
	var pending []*types.Package
	for pkg := range packageFiles {
		pending = append(pending, pkg)
	}
	sort.Slice(pending, func(i, j int) bool { return pending[i].Path() < pending[j].Path() })
	initialized := make(map[*types.Package]bool)
	for len(pending) > 0 {
		ready := -1
		for i, pkg := range pending {
			blocked := false
			for _, dep := range pkg.Imports() {
				if packageFiles[dep] != nil && !initialized[dep] {
					blocked = true
					break
				}
			}
			if !blocked {
				ready = i
				break
			}
		}
		if ready < 0 {
			c.fail(c.files[0], "native package startup has a dependency cycle")
			return
		}
		pkg := pending[ready]
		pending = append(pending[:ready], pending[ready+1:]...)
		initialized[pkg] = true
		order := c.nativeInitOrder
		if pkg != c.pkg {
			order = c.dependencies.initializers[pkg]
		}
		for _, initializer := range order {
			if len(initializer.Lhs) == 0 {
				continue
			}
			owner := owners[initializer.Lhs[0]]
			if owner == nil {
				c.fail(initializer.Rhs, "native initializer has no retained declaration owner")
				return
			}
			var lhs []ast.Expr
			for _, obj := range initializer.Lhs {
				id := &ast.Ident{Name: obj.Name(), NamePos: initializer.Rhs.Pos()}
				c.info.Uses[id] = obj
				c.info.Types[id] = types.TypeAndValue{Type: obj.Type()}
				lhs = append(lhs, id)
			}
			name := &ast.Ident{Name: c.fresh("go_native_variable_initializer_"), NamePos: initializer.Rhs.Pos()}
			sig := types.NewSignatureType(nil, nil, nil, types.NewTuple(), types.NewTuple(), false)
			fn := types.NewFunc(name.Pos(), pkg, name.Name, sig)
			c.info.Defs[name] = fn
			c.bindings[fn] = binding{module: owner, name: name.Name}
			decl := &ast.FuncDecl{Name: name, Type: &ast.FuncType{Func: initializer.Rhs.Pos(), Params: &ast.FieldList{}}, Body: &ast.BlockStmt{Lbrace: initializer.Rhs.Pos(), List: []ast.Stmt{&ast.AssignStmt{Lhs: lhs, Tok: token.ASSIGN, TokPos: initializer.Rhs.Pos(), Rhs: []ast.Expr{initializer.Rhs}}}, Rbrace: initializer.Rhs.End()}}
			owner.file.Decls = append(owner.file.Decls, decl)
			state.calls = append(state.calls, fn)
		}
		for _, file := range packageFiles[pkg] {
			for _, decl := range file.Decls {
				if fn, ok := decl.(*ast.FuncDecl); ok && fn.Name.Name == "init" {
					state.calls = append(state.calls, c.object(fn.Name))
				}
			}
		}
	}
	// All storage is zeroed and rooted before any package initializer executes.
	for slot, global := range state.orderedGlobals {
		c.active = global.module
		typ := c.typename(global.object.Type(), global.module.file)
		layout := c.fresh("native_global_layout_")
		c.managed.frames = append(c.managed.frames, layout)
		var out strings.Builder
		fmt.Fprintf(&out, "%s :: (execution: *GoManagedExecution) {\n if execution.%s != null {return}\n if execution.%s < 0 {\n probe: %s\n base:=cast(*void)*probe\n layout:=GoLayoutBegin(*execution.gc.registry,cast(s64)size_of(%s),cast(s64)size_of(usize))\n", global.allocate, global.field, layout, typ, typ)
		c.managedLayoutFields(&out, global.object.Type(), "probe", "base")
		fmt.Fprintf(&out, " if !GoLayoutEnd(*execution.gc.registry,layout) {GoFatalAbort(\"Go collector: invalid native global storage\")}\n execution.%s=layout\n }\n data:=GoNew(*execution.gc,execution.%s)\n execution.%s=data\n GoFrameSet(*execution.gc,execution.native_global_frame,%d*cast(s64)size_of(usize),data)\n}\n", layout, layout, global.field, slot)
		fmt.Fprintf(&out, "%s :: (execution: *GoManagedExecution) -> *%s {return cast(*%s)execution.%s}\n", global.project, typ, typ, global.field)
		global.module.externs = append(global.module.externs, out.String())
	}
}
