package main

import (
	"go/ast"
	"go/token"
	"go/types"
	"io"
	"strings"
)

type hostBridge struct {
	library  string
	variable types.Object
	methods  []*ast.Field
}

// Recover the complete exporter-owned interface, storage and setter together.
// Every storage use must be a direct method invocation or the setter's write;
// method values, replacement setters and escaped interfaces remain unsupported.
func (c *converter) indexHostBridges() error {
	c.hostCalls = make(map[types.Object]*hostBridge)
	for _, file := range c.files {
		m := c.modules[file]
		if m == nil || !m.generated {
			continue
		}
		for i, decl := range file.Decls {
			group, ok := decl.(*ast.GenDecl)
			if !ok || group.Tok != token.TYPE || len(group.Specs) != 1 {
				continue
			}
			spec := group.Specs[0].(*ast.TypeSpec)
			shape, ok := spec.Type.(*ast.InterfaceType)
			if !ok || spec.Name.Name != m.guard+"Host" {
				continue
			}
			invalid := func() error {
				return c.unsupported(spec, "generated host bridge needs its exact interface, storage, setter and direct calls")
			}
			if i+2 >= len(file.Decls) || spec.Assign.IsValid() || spec.TypeParams != nil || group.Doc == nil || len(group.Doc.List) == 0 ||
				group.Doc.List[len(group.Doc.List)-1].Text != "// "+spec.Name.Name+" bridges '#foreign host_api' declarations to the embedding Go program." {
				return invalid()
			}
			// Exporter import ownership comments can directly precede this
			// declaration and therefore share its Go documentation group.
			for _, comment := range group.Doc.List[:len(group.Doc.List)-1] {
				if !strings.HasPrefix(comment.Text, "// #import ") {
					return invalid()
				}
			}
			storage, ok := file.Decls[i+1].(*ast.GenDecl)
			if !ok || storage.Tok != token.VAR || len(storage.Specs) != 1 {
				return invalid()
			}
			value := storage.Specs[0].(*ast.ValueSpec)
			if len(value.Names) != 1 || len(value.Values) != 0 || value.Names[0].Name != strings.ToLower(m.guard[:1])+m.guard[1:]+"Host" || !sameExpr(c, value.Type, spec.Name) {
				return invalid()
			}
			setter, ok := file.Decls[i+2].(*ast.FuncDecl)
			if !ok || setter.Recv != nil || setter.Name.Name != "Set"+spec.Name.Name || setter.Body == nil || len(setter.Body.List) != 1 || c.uses[c.object(setter.Name)] != 0 {
				return invalid()
			}
			sig := c.object(setter.Name).Type().(*types.Signature)
			if sig.Variadic() || sig.TypeParams().Len() != 0 || sig.Params().Len() != 1 || sig.Results().Len() != 0 || !types.Identical(sig.Params().At(0).Type(), c.object(spec.Name).Type()) {
				return invalid()
			}
			assign, ok := setter.Body.List[0].(*ast.AssignStmt)
			if !ok || assign.Tok != token.ASSIGN || len(assign.Lhs) != 1 || len(assign.Rhs) != 1 || !sameExpr(c, assign.Lhs[0], value.Names[0]) || ident(assign.Rhs[0]) == nil || c.object(ident(assign.Rhs[0])) != sig.Params().At(0) || c.uses[c.object(spec.Name)] != 2 {
				return invalid()
			}
			bridge := &hostBridge{variable: c.object(value.Names[0]), methods: shape.Methods.List}
			methods := make(map[types.Object]bool)
			for _, field := range bridge.methods {
				if len(field.Names) != 1 || !field.Names[0].IsExported() {
					return invalid()
				}
				method, ok := c.object(field.Names[0]).(*types.Func)
				if !ok {
					return invalid()
				}
				methodSig := method.Type().(*types.Signature)
				if methodSig.Variadic() || methodSig.Results().Len() > 1 || methodSig.TypeParams().Len() != 0 {
					return invalid()
				}
				typ, ok := field.Type.(*ast.FuncType)
				if !ok || typ.TypeParams != nil || typ.Params == nil {
					return invalid()
				}
				for _, param := range typ.Params.List {
					if len(param.Names) != 1 || !param.Names[0].IsExported() {
						return invalid()
					}
				}
				if typ.Results != nil && (len(typ.Results.List) != 1 || len(typ.Results.List[0].Names) != 0) {
					return invalid()
				}
				methods[method] = true
			}
			allowed := map[*ast.Ident]bool{ident(assign.Lhs[0]): true}
			valid := len(methods) > 0
			ast.Inspect(file, func(node ast.Node) bool {
				call, ok := node.(*ast.CallExpr)
				if !ok {
					return true
				}
				selector, ok := ast.Unparen(call.Fun).(*ast.SelectorExpr)
				if !ok || ident(selector.X) == nil || c.object(ident(selector.X)) != bridge.variable {
					return true
				}
				if !methods[c.object(selector.Sel)] || call.Ellipsis.IsValid() {
					valid = false
				}
				allowed[ident(selector.X)] = true
				return true
			})
			if !valid || len(allowed) != c.uses[bridge.variable] {
				return invalid()
			}
			bridge.library = c.fresh("GoHost_")
			for _, field := range bridge.methods {
				obj := c.object(field.Names[0])
				name := field.Names[0].Name
				for other, binding := range c.bindings {
					if other != obj && binding.module == m && binding.name == name {
						return c.unsupported(field, "host method collides with a recovered module declaration")
					}
				}
				c.bindings[obj] = binding{module: m, name: name}
				c.hostCalls[obj] = bridge
			}
			m.host = bridge
			c.skipped[group], c.skipped[storage], c.skipped[setter] = true, true, true
		}
	}
	return nil
}

func (c *converter) hostDeclarations(bridge *hostBridge, out io.Writer) {
	for _, field := range bridge.methods {
		typ := field.Type.(*ast.FuncType)
		var params []string
		for _, param := range typ.Params.List {
			for _, name := range param.Names {
				params = append(params, name.Name+": "+c.typeExpr(param.Type))
			}
		}
		text := c.ref(c.object(field.Names[0])) + " :: (" + strings.Join(params, ", ") + ")"
		if typ.Results != nil && len(typ.Results.List) == 1 {
			text += " -> " + c.typeExpr(typ.Results.List[0].Type)
		}
		writeLine(out, 0, text+" #foreign "+bridge.library+";")
	}
	writeLine(out, 0, "")
}

// Foreign calls always add a conversion around floating arguments. Remove
// that single ABI layer for constants; keep any nested source conversion.
func (c *converter) hostArgs(call *ast.CallExpr, signature *types.Signature) []string {
	args := make([]string, len(call.Args))
	for i, arg := range call.Args {
		conversion, ok := ast.Unparen(arg).(*ast.CallExpr)
		formal := signature.Params().At(i).Type()
		if ok && len(conversion.Args) == 1 && c.info.Types[conversion.Fun].IsType() &&
			(formal == types.Typ[types.Float32] || formal == types.Typ[types.Float64]) &&
			types.Identical(c.info.TypeOf(conversion.Fun), formal) && c.info.Types[conversion.Args[0]].Value != nil {
			arg = conversion.Args[0]
		}
		args[i] = c.expr(arg)
	}
	return args
}
