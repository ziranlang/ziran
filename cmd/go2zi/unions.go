package main

import (
	"go/ast"
	"go/constant"
	"go/token"
	"go/types"
	"strconv"
	"strings"
)

type unionField struct {
	typ  types.Type
	name string
}

type unionRecord struct {
	size   int64
	unit   int64
	fields []unionField
}

// zi2go stores a union as an aligned byte array and reads every field through
// one typed unsafe.Pointer view of its first byte. Go keeps only the accessed
// field types, so each becomes a member named by its type; a member as wide as
// the original storage keeps the exported size and alignment.
func (c *converter) indexUnions() {
	c.unions = make(map[types.Object]*unionRecord)
	widths := map[types.BasicKind]int64{types.Uint8: 1, types.Uint16: 2, types.Uint32: 4, types.Uint64: 8}
	for _, f := range c.files {
		if m := c.modules[f]; m == nil || !m.generated {
			continue
		}
		for _, decl := range f.Decls {
			group, ok := decl.(*ast.GenDecl)
			if !ok || group.Tok != token.TYPE {
				continue
			}
			for _, spec := range group.Specs {
				s, ok := spec.(*ast.TypeSpec)
				if !ok || s.Assign.IsValid() || s.TypeParams != nil {
					continue
				}
				obj := c.object(s.Name)
				named, ok := obj.Type().(*types.Named)
				if !ok || named.NumMethods() != 0 {
					continue
				}
				record, ok := named.Underlying().(*types.Struct)
				if !ok || record.NumFields() != 2 || record.Field(0).Name() != "_" || record.Field(1).Name() != "data" || record.Tag(0) != "" || record.Tag(1) != "" {
					continue
				}
				alignment, ok := record.Field(0).Type().(*types.Array)
				if !ok || alignment.Len() != 0 {
					continue
				}
				unit, ok := alignment.Elem().(*types.Basic)
				if !ok {
					continue
				}
				data, ok := record.Field(1).Type().(*types.Array)
				if !ok {
					continue
				}
				element, ok := data.Elem().(*types.Basic)
				width := widths[unit.Kind()]
				if !ok || element.Kind() != types.Uint8 || width == 0 || data.Len() < width || data.Len()%width != 0 {
					continue
				}
				c.unions[obj] = &unionRecord{size: data.Len(), unit: width}
			}
		}
	}
	if len(c.unions) == 0 {
		return
	}
	for _, f := range c.files {
		ast.Inspect(f, func(n ast.Node) bool {
			star, ok := n.(*ast.StarExpr)
			if !ok {
				return true
			}
			obj, t, _ := c.unionAccess(star)
			if obj == nil {
				return true
			}
			record := c.unions[obj]
			for _, field := range record.fields {
				if types.Identical(field.typ, t) {
					return true
				}
			}
			record.fields = append(record.fields, unionField{typ: t})
			return true
		})
	}
	for obj, record := range c.unions {
		widest := int64(0)
		aligned := int64(1)
		for _, field := range record.fields {
			size := c.sizes.Sizeof(field.typ)
			if size > record.size {
				delete(c.unions, obj)
				break
			}
			widest = max(widest, size)
			aligned = max(aligned, c.sizes.Alignof(field.typ))
		}
		if c.unions[obj] == nil {
			continue
		}
		if widest < record.size || aligned < record.unit {
			unit := map[int64]types.Type{1: types.Typ[types.Uint8], 2: types.Typ[types.Uint16], 4: types.Typ[types.Uint32], 8: types.Typ[types.Uint64]}[record.unit]
			if record.size == record.unit {
				record.fields = append(record.fields, unionField{typ: unit})
			} else {
				record.fields = append(record.fields, unionField{typ: types.NewArray(unit, record.size/record.unit)})
			}
		}
		taken := make(map[string]bool)
		for i := range record.fields {
			name := "as_" + unionTypeName(record.fields[i].typ)
			for suffix := 1; taken[name]; suffix++ {
				name = "as_" + unionTypeName(record.fields[i].typ) + "_" + strconv.Itoa(suffix)
			}
			taken[name] = true
			record.fields[i].name = name
		}
	}
}

func unionTypeName(t types.Type) string {
	switch t := t.(type) {
	case *types.Basic:
		names := map[types.BasicKind]string{
			types.Bool: "bool", types.Int: "isize", types.Int8: "s8", types.Int16: "s16", types.Int32: "s32", types.Int64: "s64",
			types.Uint: "usize", types.Uint8: "u8", types.Uint16: "u16", types.Uint32: "u32", types.Uint64: "u64",
			types.Float32: "float32", types.Float64: "float64",
		}
		if name := names[t.Kind()]; name != "" {
			return name
		}
	case *types.Pointer:
		return "pointer"
	case *types.Named:
		return strings.ToLower(t.Obj().Name())
	case *types.Alias:
		return strings.ToLower(t.Obj().Name())
	case *types.Array:
		return "array" + strconv.FormatInt(t.Len(), 10) + "_" + unionTypeName(t.Elem())
	}
	return "value"
}

// Match *(*T)(unsafe.Pointer(&owner.data[0])) for a recovered union owner.
func (c *converter) unionAccess(star *ast.StarExpr) (types.Object, types.Type, ast.Expr) {
	if len(c.unions) == 0 {
		return nil, nil, nil
	}
	view, ok := ast.Unparen(star.X).(*ast.CallExpr)
	if !ok || len(view.Args) != 1 || view.Ellipsis.IsValid() || !c.info.Types[view.Fun].IsType() {
		return nil, nil, nil
	}
	pointer, ok := c.info.TypeOf(view).(*types.Pointer)
	if !ok {
		return nil, nil, nil
	}
	bridge, ok := ast.Unparen(view.Args[0]).(*ast.CallExpr)
	if !ok || len(bridge.Args) != 1 || bridge.Ellipsis.IsValid() {
		return nil, nil, nil
	}
	if pkg, name := c.symbol(bridge.Fun); pkg != "unsafe" || name != "Pointer" {
		return nil, nil, nil
	}
	address, ok := ast.Unparen(bridge.Args[0]).(*ast.UnaryExpr)
	if !ok || address.Op != token.AND {
		return nil, nil, nil
	}
	index, ok := ast.Unparen(address.X).(*ast.IndexExpr)
	if !ok {
		return nil, nil, nil
	}
	if value := c.info.Types[index.Index].Value; value == nil || value.Kind() != constant.Int || constant.Sign(value) != 0 {
		return nil, nil, nil
	}
	data, ok := ast.Unparen(index.X).(*ast.SelectorExpr)
	if !ok || data.Sel.Name != "data" {
		return nil, nil, nil
	}
	selection := c.info.Selections[data]
	if selection == nil || selection.Kind() != types.FieldVal || len(selection.Index()) != 1 {
		return nil, nil, nil
	}
	owner := selection.Recv()
	if p, ok := owner.(*types.Pointer); ok {
		owner = p.Elem()
	}
	named, ok := types.Unalias(owner).(*types.Named)
	if !ok || c.unions[named.Obj()] == nil {
		return nil, nil, nil
	}
	return named.Obj(), pointer.Elem(), data.X
}

func (c *converter) unionField(obj types.Object, t types.Type) string {
	for _, field := range c.unions[obj].fields {
		if types.Identical(field.typ, t) {
			return field.name
		}
	}
	return ""
}
