package main

import (
	"fmt"
	"go/ast"
	"go/types"
	"strings"
)

func (c *converter) managedDescriptor(name, execution string) string {
	for _, d := range c.managed.types {
		if d.name != name {
			continue
		}
		if d.init == "" {
			return "*" + execution + "." + name
		}
		return c.managedDescriptorName(d, d.init) + "(" + execution + ")"
	}
	return "null"
}

func (c *converter) managedDescriptorName(d managedType, name string) string {
	if d.owner != c.active {
		if alias := c.importAlias(d.owner); alias != "" {
			return alias + "." + name
		}
	}
	return name
}

func (c *converter) managedStoredOperation(name string, hash bool) string {
	for _, d := range c.managed.types {
		if d.name != name {
			continue
		}
		prefix, operation := "GoEqual", d.equal
		if hash {
			prefix, operation = "GoHash", d.hash
		}
		if d.direct || d.kind == "Int" || d.kind == "Uint" {
			return prefix + "ManagedWordStorage"
		}
		if d.lazy {
			return c.managedDescriptorName(d, operation)
		}
		return prefix + operation
	}
	return "null"
}

func (c *converter) managedPointerType(t types.Type, node ast.Node) string {
	index := len(c.managed.types)
	d := managedType{typ: t, name: fmt.Sprintf("type_%d", index), base: "*void", kind: "Pointer", equal: "Word", hash: "Word", direct: true, owner: c.active, init: c.fresh("GoManagedDescribe_")}
	d.methods = managedMethodSet(t)
	c.managed.types = append(c.managed.types, d)
	d.elem = c.managedType(t.Underlying().(*types.Pointer).Elem(), node)
	c.managed.types[index] = d
	if c.err != nil {
		return d.name
	}
	child := c.managedDescriptor(d.elem, "execution")
	var b strings.Builder
	fmt.Fprintf(&b, "%s :: (execution: *GoManagedExecution) -> *GoType {\n if execution.%s_state == 0 {\n execution.%s_state=1\n unused %s\n", d.init, d.name, d.name, child)
	c.managedFillMethods(&b, d, node)
	fmt.Fprintf(&b, " execution.%s_state=2\n }\n return *execution.%s\n}\n", d.name, d.name)
	c.active.externs = append(c.active.externs, b.String())
	return d.name
}

func (c *converter) managedAggregateType(t types.Type, node ast.Node) string {
	index := len(c.managed.types)
	d := managedType{typ: t, name: fmt.Sprintf("type_%d", index), owner: c.active, init: c.fresh("GoManagedDescribe_"), lazy: true}
	d.base = c.typename(t, node)
	switch t.Underlying().(type) {
	case *types.Struct:
		d.kind = "Struct"
	case *types.Array:
		d.kind = "Array"
	case *types.Slice:
		d.kind = "Slice"
	case *types.Signature:
		d.kind = "Func"
	default:
		return c.fail(node, "managed aggregate descriptor for %s is not implemented", t)
	}
	if types.Comparable(t) {
		d.equal = c.fresh("GoManagedEqual_")
		d.hash = c.fresh("GoManagedHash_")
	}
	d.methods = managedMethodSet(t)
	if managedJSONRawValue(t) {
		d.methods = nil
	}
	c.managed.types = append(c.managed.types, d)
	switch u := t.Underlying().(type) {
	case *types.Struct:
		for i := 0; i < u.NumFields(); i++ {
			d.fields = append(d.fields, c.managedType(u.Field(i).Type(), node))
		}
	case *types.Array:
		d.elem = c.managedType(u.Elem(), node)
		d.length = u.Len()
	case *types.Slice:
		d.elem = c.managedType(u.Elem(), node)
	}
	if c.managed.json && managedJSONNeedsPointer(t) {
		d.jsonPointer = c.managedType(types.NewPointer(t), node)
	}
	c.managed.types[index] = d
	if c.err != nil {
		return d.name
	}
	alignType := c.fresh("GoManagedAlignment_")
	var b strings.Builder
	fmt.Fprintf(&b, "%s :: struct { prefix: u8; value: %s }\n%s :: (execution: *GoManagedExecution) -> *GoType {\n if execution.%s_state != 0 {return *execution.%s}\n execution.%s_state=1\n gc:=*execution.gc\n descriptor:=*execution.%s\n probe: %s\n alignment: %s\n", alignType, d.base, d.init, d.name, d.name, d.name, d.name, d.base, alignType)
	key := types.TypeString(t, func(p *types.Package) string { return p.Path() })
	name := types.TypeString(t, func(p *types.Package) string { return p.Name() })
	name = strings.ReplaceAll(name, "interface{}", "interface {}")
	fmt.Fprintf(&b, " descriptor.key=%s\n descriptor.name=%s\n descriptor.kind=.%s\n descriptor.size=cast(s64)size_of(%s)\n layout:=GoLayoutBegin(*gc.registry,descriptor.size,cast(s64)(cast(usize)*alignment.value-cast(usize)*alignment))\n", quote(key), quote(name), d.kind, d.base)
	c.managedLayoutFields(&b, t, "probe", "cast(*void)*probe")
	fmt.Fprintln(&b, " if !GoLayoutEnd(*gc.registry,layout) {GoFatalAbort(\"Go collector: invalid generated aggregate\")}\n descriptor.layout=layout")
	if d.elem != "" {
		fmt.Fprintf(&b, " descriptor.elem=%s\n", c.managedDescriptor(d.elem, "execution"))
	}
	if d.kind == "Slice" {
		fmt.Fprintln(&b, " descriptor.nativeSlice=true")
	}
	if d.kind == "Array" {
		fmt.Fprintf(&b, " descriptor.length=%d\n", d.length)
	}
	if u, ok := t.Underlying().(*types.Struct); ok && u.NumFields() > 0 {
		for i, child := range d.fields {
			f := u.Field(i)
			packagePath := ""
			if !f.Exported() && f.Pkg() != nil {
				packagePath = f.Pkg().Path()
			}
			fmt.Fprintf(&b, " execution.%s_fields[%d]=.{name=%s,type=%s,offset=cast(s64)(cast(usize)*probe.%s-cast(usize)*probe),exported=%t,embedded=%t,packagePath=%s,tag=%s}\n", d.name, i, quote(f.Name()), c.managedDescriptor(child, "execution"), c.field(f), f.Exported(), f.Embedded(), quote(packagePath), quote(u.Tag(i)))
		}
		fmt.Fprintf(&b, " descriptor.fields=execution.%s_fields[:]\n", d.name)
	}
	if d.equal != "" {
		fmt.Fprintf(&b, " descriptor.equal=%s\n descriptor.hash=%s\n", d.equal, d.hash)
	}
	if d.jsonPointer != "" {
		fmt.Fprintf(&b, " descriptor.jsonPointer=%s\n", c.managedDescriptor(d.jsonPointer, "execution"))
	}
	c.managedFillMethods(&b, d, node)
	fmt.Fprintf(&b, " GoTypeRegister(gc,descriptor)\n execution.%s_state=2\n return descriptor\n}\n", d.name)
	c.active.externs = append(c.active.externs, b.String())
	if d.equal != "" {
		c.managedAggregateOperations(d)
	}
	return d.name
}

func (c *converter) managedAggregateOperations(d managedType) {
	for _, hash := range []bool{false, true} {
		var b strings.Builder
		if hash {
			fmt.Fprintf(&b, "%s :: (gc: *GoContext, value: *void, seed: u64) -> u64 {\n left:=cast(*%s)value\n result:=seed\n", d.hash, d.base)
		} else {
			fmt.Fprintf(&b, "%s :: (gc: *GoContext, a: *void, b: *void) -> bool {\n left:=cast(*%s)a\n right:=cast(*%s)b\n", d.equal, d.base, d.base)
		}
		emit := func(child, field string) {
			operation := c.managedStoredOperation(child, hash)
			if hash {
				fmt.Fprintf(&b, " result=%s(gc,cast(*void)*(left%s),result)\n", operation, field)
			} else {
				fmt.Fprintf(&b, " if !%s(gc,cast(*void)*(left%s),cast(*void)*(right%s)) {return false}\n", operation, field, field)
			}
		}
		switch u := d.typ.Underlying().(type) {
		case *types.Struct:
			for i, child := range d.fields {
				if u.Field(i).Name() != "_" {
					emit(child, "."+c.field(u.Field(i)))
				}
			}
		case *types.Array:
			if u.Len() > 0 {
				fmt.Fprintf(&b, " for index: cast(s64)0..%d {\n", u.Len()-1)
				emit(d.elem, ".*[index]")
				fmt.Fprintln(&b, " }")
			}
		}
		if hash {
			fmt.Fprintln(&b, " return result\n}")
		} else {
			fmt.Fprintln(&b, " return true\n}")
		}
		c.active.externs = append(c.active.externs, b.String())
	}
}
