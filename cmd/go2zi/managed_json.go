package main

import (
	"fmt"
	"go/ast"
	"go/types"
	"strings"
)

func managedJSONType(t types.Type) string {
	if t == nil {
		return ""
	}
	n, ok := types.Unalias(t).(*types.Named)
	if !ok || n.Obj().Pkg() == nil {
		return ""
	}
	pkg, name := n.Obj().Pkg().Path(), n.Obj().Name()
	if pkg == "encoding/json/internal/jsonopts" && name == "Options" {
		return "*GoJsonOptions"
	}
	if pkg == "encoding/json/jsontext" {
		switch name {
		case "Token":
			return "GoJsonToken"
		case "Encoder":
			return "GoJsonEncoder"
		case "Decoder":
			return "GoJsonDecoder"
		}
	}
	return ""
}

func managedJSONRawValue(t types.Type) bool {
	n, ok := types.Unalias(t).(*types.Named)
	return ok && n.Obj().Pkg() != nil && n.Obj().Pkg().Path() == "encoding/json/jsontext" && n.Obj().Name() == "Value"
}

func jsonPackage(pkg string) bool {
	return pkg == "encoding/json/v2" || pkg == "encoding/json/jsontext"
}

func (c *converter) managedJSONValue(exp ast.Expr) (string, bool) {
	if c.managed == nil || c.active.generated {
		return "", false
	}
	sel, ok := ast.Unparen(exp).(*ast.SelectorExpr)
	if !ok {
		return "", false
	}
	if selection := c.info.Selections[sel]; selection != nil {
		if fn, ok := selection.Obj().(*types.Func); ok && fn.Pkg() != nil && jsonPackage(fn.Pkg().Path()) {
			return c.fail(exp, "native JSON v2: JSON method values require a checked native callable adapter"), true
		}
		return "", false
	}
	obj := c.object(sel.Sel)
	if obj != nil && obj.Pkg() != nil {
		if _, ok := obj.(*types.Func); ok && jsonPackage(obj.Pkg().Path()) {
			return c.fail(exp, "native JSON v2: JSON function values require a checked native callable adapter"), true
		}
		if c.managed.json && obj.Pkg().Path() == "errors" && obj.Name() == "ErrUnsupported" {
			return c.fail(exp, "native JSON v2: errors.ErrUnsupported custom-method fallback has no checked native sentinel adapter"), true
		}
	}
	if obj != nil && obj.Pkg() != nil && obj.Pkg().Path() == "io" && obj.Name() == "EOF" {
		c.active.stdlib["go_json_text"] = true
		return c.managedRoot("GoJsonEOF(*__go_execution.gc)", obj.Type()), true
	}

	if obj == nil || obj.Pkg() == nil || obj.Pkg().Path() != "encoding/json/jsontext" || managedJSONType(obj.Type()) != "GoJsonToken" {
		return "", false
	}
	raw := ""
	switch obj.Name() {
	case "Null":
		raw = "null"
	case "True":
		raw = "true"
	case "False":
		raw = "false"
	case "BeginObject":
		raw = "{"
	case "EndObject":
		raw = "}"
	case "BeginArray":
		raw = "["
	case "EndArray":
		raw = "]"
	default:
		return c.fail(exp, "native JSON v2: unsupported jsontext token variable %s", obj.Name()), true
	}
	c.active.stdlib["go_json_text"] = true
	helper := c.fresh("GoManagedJsonToken_")
	c.active.externs = append(c.active.externs, fmt.Sprintf("%s :: () -> GoJsonToken {value: GoJsonToken=.{raw=%s};return value}\n", helper, quote(raw)))
	return helper + "()", true
}

func (c *converter) managedJSONDescriptor(t types.Type, node ast.Node) string {
	base := managedJSONType(t)
	d := managedType{typ: t, name: fmt.Sprintf("type_%d", len(c.managed.types)), base: base, kind: "Struct", owner: c.active, init: c.fresh("GoManagedJsonDescribe_"), lazy: true}
	layout := "4"
	switch base {
	case "*GoJsonOptions":
		d.kind = "Pointer"
		d.direct = true
		layout = "0"
	case "GoJsonEncoder":
		layout = "2"
	case "GoJsonDecoder":
		layout = "3"
	}
	c.managed.types = append(c.managed.types, d)
	c.active.stdlib["go_json_text"] = true
	size := "cast(s64)size_of(" + base + ")"
	initLayout := "GoJsonLayout(gc," + layout + ")"
	if d.direct {
		initLayout = "GoLayoutBegin(*gc.registry,cast(s64)size_of(usize),cast(s64)size_of(usize))"
	}
	body := fmt.Sprintf("%s :: (execution: *GoManagedExecution)->*GoType {\n if execution.%s_state!=0 {return *execution.%s}\n execution.%s_state=1\n gc:=*execution.gc\n descriptor:=*execution.%s\n descriptor.key=%s\n descriptor.name=%s\n descriptor.kind=.%s\n descriptor.size=%s\n descriptor.direct=%t\n descriptor.layout=%s\n", d.init, d.name, d.name, d.name, d.name, quote(types.TypeString(t, func(p *types.Package) string { return p.Path() })), quote(types.TypeString(t, func(p *types.Package) string { return p.Name() })), d.kind, size, d.direct, initLayout)
	if d.direct {
		body += " GoLayoutPointer(*gc.registry,descriptor.layout,0)\n unused GoLayoutEnd(*gc.registry,descriptor.layout)\n"
	}
	body += fmt.Sprintf(" GoTypeRegister(gc,descriptor)\n execution.%s_state=2\n return descriptor\n}\n", d.name)
	c.active.externs = append(c.active.externs, body)
	return d.name
}

func (c *converter) managedJSONCall(call *ast.CallExpr) (string, bool) {
	if c.managed == nil || c.active.generated || c.info.Types[call.Fun].IsType() {
		return "", false
	}
	pkg, name := c.foreignSymbol(call.Fun)
	var selection *types.Selection
	var selector *ast.SelectorExpr
	if s, ok := ast.Unparen(call.Fun).(*ast.SelectorExpr); ok {
		selector = s
		selection = c.info.Selections[s]
		if selection != nil {
			fn, ok := selection.Obj().(*types.Func)
			if !ok || fn.Pkg() == nil {
				return "", false
			}
			pkg, name = fn.Pkg().Path(), fn.Name()
		}
	}
	if !jsonPackage(pkg) {
		return "", false
	}
	if c.managed.frame == nil {
		return c.fail(call, "native JSON v2: call requires an owned execution frame"), true
	}
	sig, ok := c.info.TypeOf(call.Fun).(*types.Signature)
	if !ok || sig.TypeParams().Len() != 0 {
		return c.fail(call, "native JSON v2: generic function/options callbacks need a separate checked adapter"), true
	}
	c.active.stdlib["go_json_codec"] = true
	c.active.stdlib["go_errors"] = true
	c.managed.json = true
	helper := c.fresh("GoManagedJson" + name + "_")
	declarations := []string{"__go_execution: *GoManagedExecution", "__go_frame: s64"}
	arguments := []string{"__go_execution", "__go_frame"}
	params := make([]string, 0, len(call.Args))
	receiver := ""
	if selection != nil {
		if len(selection.Index()) != 1 {
			return c.fail(call, "native JSON v2: promoted coder/token methods require a direct checked receiver"), true
		}
		if selection.Kind() == types.MethodVal {
			rt := selection.Obj().Type().(*types.Signature).Recv().Type()
			receiver = "receiver"
			declarations = append(declarations, "receiver: "+c.typename(rt, call))
			arguments = append(arguments, c.managedRoot(c.selectedReceiver(c.expr(selector.X), selection, call), rt))
		} else {
			return c.fail(call, "native JSON v2: coder/token method expressions require a checked method-value adapter"), true
		}
	}
	fixed := sig.Params().Len()
	if sig.Variadic() {
		fixed--
	}
	for i, arg := range call.Args {
		var typ types.Type
		if i < fixed || !sig.Variadic() {
			typ = sig.Params().At(i).Type()
		} else if call.Ellipsis.IsValid() {
			typ = sig.Params().At(fixed).Type()
		} else {
			typ = sig.Params().At(fixed).Type().(*types.Slice).Elem()
		}
		param := fmt.Sprintf("arg_%d", i)
		params = append(params, param)
		declarations = append(declarations, param+": "+c.typename(typ, arg))
		arguments = append(arguments, c.exprAs(arg, typ))
	}
	var body strings.Builder
	body.WriteString(" gc:=*__go_execution.gc\n options: GoSlice\n")
	if sig.Variadic() {
		optionType := sig.Params().At(fixed).Type().(*types.Slice).Elem()
		if managedJSONType(optionType) != "*GoJsonOptions" {
			return c.fail(call, "native JSON v2: unsupported variadic argument type"), true
		}
		if call.Ellipsis.IsValid() {
			fmt.Fprintf(&body, " options=%s\n", nativeSliceRaw(params[fixed]))
		} else if len(params) > fixed {
			fmt.Fprintf(&body, " option_values: [%d]*GoJsonOptions\n", len(params)-fixed)
			for i := fixed; i < len(params); i++ {
				fmt.Fprintf(&body, " option_values[%d]=%s\n", i-fixed, params[i])
			}
			fmt.Fprintf(&body, " options=.{data=cast(*void)*option_values[0],count=%d,capacity=%d}\n", len(params)-fixed, len(params)-fixed)
		}
	}
	resultType := ""
	if sig.Results().Len() > 0 {
		resultType = c.typename(c.info.TypeOf(call), call)
	}
	store := func(values ...string) {
		if len(values) == 1 {
			fmt.Fprintf(&body, " return %s\n", values[0])
			return
		}
		fmt.Fprintf(&body, " result: %s\n", resultType)
		for i, v := range values {
			fmt.Fprintf(&body, " result.value_%d=%s\n", i, c.managedResultStoredValue(sig.Results().At(i).Type(), v, call))
		}
		body.WriteString(" return result\n")
	}
	root := func(value string) {
		fmt.Fprintf(&body, " owner_frame:=GoFrameOpen(gc,gc.values.jsonTypes.rootLayout)\n GoFrameSet(gc,owner_frame,0,cast(*void)%s)\n defer GoFrameClose(gc,owner_frame)\n", value)
	}
	bytes := func(param string) string { return nativeSliceRaw(param) }
	if receiver != "" {
		rt := selection.Obj().Type().(*types.Signature).Recv().Type()
		if p, ok := types.Unalias(rt).(*types.Pointer); ok {
			rt = p.Elem()
		}
		switch managedJSONType(rt) {
		case "GoJsonToken":
			switch name {
			case "Kind":
				store("GoJsonTokenKind(gc,receiver)")
			case "String":
				store("GoJsonTokenString(gc,receiver)")
			case "Clone":
				body.WriteString(" GoJsonCheckToken(gc,receiver)\n value: GoJsonToken=.{raw=GoNewString(gc,receiver.raw)}\n")
				store("value")
			case "Bool":
				store("GoJsonTokenBool(gc,receiver)")
			default:
				return c.fail(call, "native JSON v2: jsontext.Token.%s has no checked native adapter", name), true
			}
		case "GoJsonDecoder":
			switch name {
			case "PeekKind":
				store("GoJsonPeekKind(gc,receiver)")
			case "ReadToken":
				body.WriteString(" value:=GoJsonReadToken(gc,receiver)\n")
				store("value", "receiver.error")
			case "ReadValue":
				body.WriteString(" raw:=GoJsonReadValue(gc,receiver)\n")
				store(nativeSliceResult("raw", "u8"), "receiver.error")
			case "SkipValue":
				body.WriteString(" unused GoJsonReadValue(gc,receiver)\n")
				store("receiver.error")
			default:
				return c.fail(call, "native JSON v2: jsontext.Decoder.%s has no checked native adapter", name), true
			}
		case "GoJsonEncoder":
			switch name {
			case "WriteToken":
				store("GoJsonWriteToken(gc,receiver," + params[0] + ")")
			case "WriteValue":
				store("GoJsonWriteValue(gc,receiver," + bytes(params[0]) + ")")
			default:
				return c.fail(call, "native JSON v2: jsontext.Encoder.%s has no checked native adapter", name), true
			}
		default:
			n, named := types.Unalias(rt).(*types.Named)
			if named && n.Obj().Pkg() != nil && n.Obj().Pkg().Path() == "encoding/json/jsontext" && n.Obj().Name() == "Kind" && name == "String" {
				store("GoJsonKindString(gc,receiver)")
			} else if name == "Kind" && len(params) == 0 && nativeSliceType(rt) != nil {
				fmt.Fprintf(&body, " raw: GoSlice=%s\n", nativeSliceRaw(receiver))
				store("GoJsonValueKind(raw)")
			} else {
				return c.fail(call, "native JSON v2: unsupported method %s", name), true
			}
		}
	} else {
		switch name {
		case "AllowInvalidUTF8", "AllowDuplicateNames", "Deterministic", "WithIndent", "WithIndentPrefix":
			masks := map[string]int{"AllowInvalidUTF8": 1, "AllowDuplicateNames": 2, "Deterministic": 4, "WithIndent": 8, "WithIndentPrefix": 16}
			boolean, text := "true", "\"\""
			if masks[name] < 8 {
				boolean = params[0]
			} else {
				text = params[0]
			}
			store(fmt.Sprintf("GoJsonOption(gc,%d,%s,%s)", masks[name], boolean, text))
		case "JoinOptions":
			body.WriteString(" option:=GoJsonOption(gc,0,false,\"\")\n option.* = GoJsonMerge(option.*,options)\n")
			store("option")
		case "NewEncoder":
			store("GoJsonNewEncoder(gc," + params[0] + ",options)")
		case "NewDecoder":
			store("GoJsonNewDecoder(gc," + params[0] + ",options)")
		case "String":
			store("GoJsonStringToken(gc," + params[0] + ")")
		case "Bool":
			body.WriteString(" value: GoJsonToken\n if arg_0 {value.raw=\"true\"}else{value.raw=\"false\"}\n")
			store("value")
		case "Marshal", "MarshalWrite", "MarshalEncode":
			encoder, value := "encoder", params[0]
			if name == "MarshalEncode" {
				encoder = params[0]
				value = params[1]
			} else {
				body.WriteString(" writer: GoIface\n")
				if name == "MarshalWrite" {
					fmt.Fprintf(&body, " writer=%s\n", params[0])
					value = params[1]
				}
				body.WriteString(" encoder:=GoJsonNewEncoder(gc,writer,options)\n encoder.omitNewline=true\n")
				root("encoder")
			}
			fmt.Fprintf(&body, " err:=GoJsonMarshalEncode(gc,%s,%s,options)\n", encoder, value)
			if name == "Marshal" {
				body.WriteString(" raw:=encoder.buffer.buf\n")
				store(nativeSliceResult("raw", "u8"), "err")
			} else {
				store("err")
			}
		case "Unmarshal", "UnmarshalRead", "UnmarshalDecode":
			any := types.NewInterfaceType(nil, nil).Complete()
			defaults := []types.Type{types.Typ[types.Bool], types.Typ[types.String], types.Typ[types.Float64], types.NewSlice(any), types.NewMap(types.Typ[types.String], any)}
			names := []string{"boolean", "text", "number", "array", "object"}
			body.WriteString(" defaults: GoJsonCodecTypes\n")
			for i, t := range defaults {
				d := c.managedType(t, call)
				fmt.Fprintf(&body, " defaults.%s=%s\n", names[i], c.managedDescriptor(d, "__go_execution"))
			}
			decoder, value := "decoder", params[1]
			if name == "UnmarshalDecode" {
				decoder = params[0]
			} else if name == "UnmarshalRead" {
				body.WriteString(" decoder:=GoJsonNewDecoder(gc,arg_0,options)\n")
				root("decoder")
			} else {
				body.WriteString(" raw:=arg_0\n base: GoJsonOptions\n base=GoJsonMerge(base,options)\n decoder:=GoJsonStringDecoder(gc,TextView(raw.data[0: cast(s64)raw.count]),base)\n")
				root("decoder")
			}
			fmt.Fprintf(&body, " err:=GoJsonUnmarshalDecode(gc,%s,%s,options,defaults)\n", decoder, value)
			if name != "UnmarshalDecode" {
				body.WriteString(" if err.tab!=null && err.data==GoJsonEOF(gc).data {err=GoErrorsNew(gc,\"native JSON v2: unexpected end of JSON input\")}\n")
				fmt.Fprintf(&body, " if err.tab==null {err=GoJsonFinishDecode(gc,%s)}\n", decoder)
			}
			store("err")
		default:
			return c.fail(call, "native JSON v2: %s.%s has no checked native adapter (custom option callbacks, generic marshalers and unlisted options are unsupported)", pkg, name), true
		}
	}
	if c.err != nil {
		return "", true
	}
	suffix := ""
	if resultType != "" {
		suffix = " -> " + resultType
	}
	c.active.externs = append(c.active.externs, helper+" :: ("+strings.Join(declarations, ",")+")"+suffix+" {\n"+body.String()+"}\n")
	return helper + "(" + strings.Join(arguments, ",") + ")", true
}

func managedJSONRootPaths(t types.Type) ([]string, bool) {
	switch managedJSONType(t) {
	case "*GoJsonOptions":
		return []string{""}, true
	case "GoJsonToken":
		return []string{".raw", ".owner"}, true
	case "GoJsonEncoder":
		return []string{".writer.data", ".buffer.addr", ".buffer.buf.data", ".stack.data", ".options.indent", ".options.prefix", ".error.data"}, true
	case "GoJsonDecoder":
		return []string{".reader.data", ".source", ".input.addr", ".input.buf.data", ".readBuffer.data", ".pending.data", ".stack.data", ".options.indent", ".options.prefix", ".error.data"}, true
	}
	return nil, false
}

func (c *converter) managedJSONBytesConversion(call *ast.CallExpr) (string, bool) {
	if c.managed == nil || !c.managed.json || c.active.generated || !c.info.Types[call.Fun].IsType() || len(call.Args) != 1 {
		return "", false
	}
	target, source := c.info.TypeOf(call), c.info.TypeOf(call.Args[0])
	targetString, sourceString := false, false
	if b, ok := target.Underlying().(*types.Basic); ok {
		targetString = b.Info()&types.IsString != 0
	}
	if b, ok := source.Underlying().(*types.Basic); ok {
		sourceString = b.Info()&types.IsString != 0
	}
	slice := nativeSliceType(target)
	from := nativeSliceType(source)
	toBytes := sourceString && slice != nil && types.Identical(slice.Elem(), types.Typ[types.Uint8])
	toString := targetString && from != nil && types.Identical(from.Elem(), types.Typ[types.Uint8])
	if !toBytes && !toString {
		return "", false
	}
	helper := c.fresh("GoManagedBytesConversion_")
	body := ""
	if toString {
		body = " return GoNewString(*execution.gc,TextView(value.data[0:cast(s64)value.count]))\n"
	} else {
		body = " bytes:=GoSliceMake(*execution.gc,GoLayoutBytes(*execution.gc),value.count,value.count,1)\n data:=cast(*u8)bytes.data\n for i: cast(s64)0..value.count-1 {data[i]=value[i]}\n result: " + c.typename(target, call) + "=" + nativeSliceResult("bytes", "u8") + "\n return result\n"
	}
	c.active.externs = append(c.active.externs, helper+" :: (execution: *GoManagedExecution,value: "+c.typename(source, call)+") -> "+c.typename(target, call)+" {\n"+body+"}\n")
	return c.managedRoot(helper+"(__go_execution,"+c.exprAs(call.Args[0], source)+")", target), true
}

func (c *converter) managedJSONIO(sig *types.Signature) bool {
	if c.managed == nil || !c.managed.json || c.active.generated {
		return false
	}
	if sig.Variadic() || sig.TypeParams().Len() != 0 || sig.Params().Len() != 1 || sig.Results().Len() != 2 {
		return false
	}
	bytes := nativeSliceType(sig.Params().At(0).Type())
	return bytes != nil && types.Identical(bytes.Elem(), types.Typ[types.Uint8]) && types.Identical(sig.Results().At(0).Type(), types.Typ[types.Int]) && types.Identical(sig.Results().At(1).Type(), types.Universe.Lookup("error").Type())
}

func managedJSONNeedsPointer(t types.Type) bool {
	if managedJSONRawValue(t) {
		return false
	}
	for _, method := range managedMethodSet(types.NewPointer(t)) {
		switch method.Obj().Name() {
		case "MarshalJSONTo", "UnmarshalJSONFrom", "MarshalJSON", "UnmarshalJSON", "MarshalText", "UnmarshalText", "IsZero":
			return true
		}
	}
	return false
}

func managedJSONOptionsKey(t types.Type) bool {
	if managedJSONType(t) == "*GoJsonOptions" {
		return true
	}
	switch value := t.Underlying().(type) {
	case *types.Array:
		return managedJSONOptionsKey(value.Elem())
	case *types.Struct:
		for i := 0; i < value.NumFields(); i++ {
			if managedJSONOptionsKey(value.Field(i).Type()) {
				return true
			}
		}
	}
	return false
}
