package main

import (
	"cmp"
	"context"
	"fmt"
	"slices"
	"strconv"
	"strings"

	"github.com/microsoft/TypeScript/tsc/internal/ast"
	"github.com/microsoft/TypeScript/tsc/internal/astnav"
	"github.com/microsoft/TypeScript/tsc/internal/checker"
	"github.com/microsoft/TypeScript/tsc/internal/compiler"
	"github.com/microsoft/TypeScript/tsc/internal/core"
	"github.com/microsoft/TypeScript/tsc/internal/parser"
	"github.com/microsoft/TypeScript/tsc/internal/tspath"
)

type sourceSegment struct {
	start, end                 int
	originalStart, originalEnd int
	copied                     bool
}

type sourceRewrite struct {
	checker  *checker.Checker
	original *ast.SourceFile
	text     strings.Builder
	segments []sourceSegment
	err      error
}

func (r *sourceRewrite) write(text string, start, end int, copied bool) {
	if len(text) == 0 {
		return
	}
	at := r.text.Len()
	r.text.WriteString(text)
	r.segments = append(r.segments, sourceSegment{at, r.text.Len(), start, end, copied})
}

func (r *sourceRewrite) copy(start, end int) {
	r.write(r.original.Text()[start:end], start, end, true)
}

func (r *sourceRewrite) position(offset int, end bool) int {
	boundary := offset
	if end && boundary > 0 {
		boundary--
	}
	at, _ := slices.BinarySearchFunc(r.segments, boundary, func(segment sourceSegment, pos int) int {
		if pos >= segment.end {
			return -1
		}
		if pos < segment.start {
			return 1
		}
		return 0
	})
	if at == len(r.segments) {
		return len(r.original.Text())
	}
	s := r.segments[at]
	if s.copied {
		return s.originalStart + offset - s.start
	}
	if end {
		return s.originalEnd
	}
	return s.originalStart
}

func (r *sourceRewrite) synthetic(offset int) bool {
	index, _ := slices.BinarySearchFunc(r.segments, offset, func(segment sourceSegment, pos int) int {
		if pos < segment.start {
			return 1
		}
		if pos >= segment.end {
			return -1
		}
		return 0
	})
	return index < len(r.segments) && !r.segments[index].copied
}

type sourceRewrites map[tspath.RootedFilePath]*sourceRewrite

func (rewrites sourceRewrites) span(file *ast.SourceFile, start, end int) sourceSpan {
	if r := rewrites[file.FileName()]; r != nil {
		start = r.position(start, false)
		end = max(start, r.position(end, true))
		file = r.original
	}
	return spanAt(file, start, end)
}

type sourceRewriteHost struct {
	compiler.CompilerHost
	rewrites sourceRewrites
}

func (h sourceRewriteHost) GetSourceFile(opts ast.SourceFileParseOptions) *ast.SourceFile {
	if input := h.rewrites[opts.FileName]; input != nil {
		return parser.ParseSourceFile(opts, input.text.String(), core.EnsureScriptKindFromFileName(opts.FileName))
	}
	return h.CompilerHost.GetSourceFile(opts)
}

func rewriteNativeJSX(ctx context.Context, program *compiler.Program) (sourceRewrites, error) {
	rewrites := make(sourceRewrites)
	files := slices.Clone(program.GetSourceFiles())
	slices.SortFunc(files, func(a, b *ast.SourceFile) int { return cmp.Compare(a.FileName(), b.FileName()) })
	for _, file := range files {
		if err := ctx.Err(); err != nil {
			return nil, err
		}
		if file.IsDeclarationFile {
			continue
		}
		c, done := program.GetTypeCheckerForFile(ctx, file)
		r := &sourceRewrite{original: file, checker: c}
		changed := r.copyJSX(file.AsNode(), 0, len(file.Text()))
		done()
		r.checker = nil
		if changed {
			rewrites[file.FileName()] = r
		}
		if r.err != nil {
			return nil, r.err
		}
	}
	return rewrites, nil
}

func isJSX(node *ast.Node) bool {
	return node.Kind == ast.KindJsxElement || node.Kind == ast.KindJsxSelfClosingElement || node.Kind == ast.KindJsxFragment
}

func (r *sourceRewrite) copyJSX(node *ast.Node, start, end int) bool {
	at := start
	var visit func(*ast.Node) bool
	visit = func(child *ast.Node) bool {
		if isJSX(child) {
			begin := astnav.GetStartOfNode(child, r.original, false)
			r.copy(at, begin)
			r.jsxCall(child, begin)
			at = child.End()
			return r.err != nil
		}
		if child.Kind == ast.KindCallExpression && child.Expression().Kind == ast.KindIdentifier && child.Expression().Text() == "number" && r.checker.GetSymbolAtLocation(child.Expression()) == nil {
			name := child.Expression()
			begin := astnav.GetStartOfNode(name, r.original, false)
			r.copy(at, begin)
			r.write("Number", begin, name.End(), false)
			at = name.End()
		}
		if child.Kind == ast.KindElementAccessExpression {
			element := child.AsElementAccessExpression()
			index := element.ArgumentExpression
			if r.checker.GetTypeAtLocation(index).Flags()&checker.TypeFlagsBigIntLike != 0 {
				if visit(element.Expression) {
					return true
				}
				begin := astnav.GetStartOfNode(index, r.original, false)
				r.copy(at, begin)
				r.write("(", begin, index.End(), false)
				r.copyJSX(index, begin, index.End())
				r.write(" as never)", begin, index.End(), false)
				at = index.End()
				return r.err != nil
			}
		}
		return child.ForEachChild(visit)
	}
	visit(node)
	r.copy(at, end)
	return at != start
}

func (r *sourceRewrite) jsxError(node *ast.Node, code, message string) {
	r.err = frontendError{nodeSpan(r.original, node), "ts2zi.jsx." + code, message}
}

func (r *sourceRewrite) jsxCall(node *ast.Node, start int) {
	var tag, attributes *ast.Node
	var typeArguments *ast.NodeList
	var children []*ast.Node
	switch node.Kind {
	case ast.KindJsxSelfClosingElement:
		item := node.AsJsxSelfClosingElement()
		tag, attributes, typeArguments = item.TagName, item.Attributes, item.TypeArguments
	case ast.KindJsxElement:
		item := node.AsJsxElement()
		children = item.Children.Nodes
		opening := item.OpeningElement.AsJsxOpeningElement()
		tag, attributes, typeArguments = opening.TagName, opening.Attributes, opening.TypeArguments
	default:
		r.jsxError(node, "fragment", "native JSX fragments require a component contract")
		return
	}
	if typeArguments != nil {
		r.jsxError(node, "type_arguments", "native JSX type arguments require generic procedure lowering")
		return
	}
	put := func(text string) { r.write(text, start, node.End(), false) }
	tagStart := astnav.GetStartOfNode(tag, r.original, false)
	signatures := r.checker.GetSignaturesOfType(r.checker.GetTypeAtLocation(tag), checker.SignatureKindCall)
	initialize := len(signatures) == 1 && len(signatures[0].Parameters()) > 0 && len(signatures[0].TypeParameters()) == 0
	put("(")
	r.copy(tagStart, tag.End())
	put("(")
	if initialize {
		put("nativeInit<typeof ")
		r.copy(tagStart, tag.End())
		put(" extends (props: infer NativeProps, ...args: never[]) => unknown ? NativeProps : never>(")
	}
	put("{")
	seen := make(map[string]bool)
	for _, attribute := range attributes.AsJsxAttributes().Properties.Nodes {
		if attribute.Kind != ast.KindJsxAttribute || attribute.Name().Kind != ast.KindIdentifier {
			r.jsxError(attribute, "attribute", "native JSX requires a named property")
			return
		}
		name := attribute.Name()
		if seen[name.Text()] {
			r.jsxError(name, "duplicate_property", "duplicate JSX property "+name.Text())
			return
		}
		seen[name.Text()] = true
		r.copy(astnav.GetStartOfNode(name, r.original, false), name.End())
		put(": ")
		value := attribute.Initializer()
		switch {
		case value == nil:
			put("true")
		case value.Kind == ast.KindJsxExpression && value.Expression() != nil:
			value = value.Expression()
			r.copyJSX(value, astnav.GetStartOfNode(value, r.original, false), value.End())
		case value.Kind == ast.KindStringLiteral:
			span := nodeSpan(r.original, value)
			r.write(strconv.Quote(value.Text()), span.Start, span.End, false)
		default:
			r.jsxError(value, "property_value", fmt.Sprintf("native JSX cannot lower %s as a property value", value.KindString()))
			return
		}
		put(", ")
	}
	if len(children) > 0 {
		r.jsxChildren(tag, children, seen["children"])
	}
	put("}")
	if initialize {
		put(")")
	}
	put("))")
}

type jsxChild struct {
	node *ast.Node
	text string
}

func (r *sourceRewrite) jsxChildren(tag *ast.Node, children []*ast.Node, explicit bool) {
	values := make([]jsxChild, 0, len(children))
	for _, child := range children {
		switch child.Kind {
		case ast.KindJsxText:
			if text := nativeJSXText(child.AsJsxText().Text); text != "" {
				values = append(values, jsxChild{child, strconv.Quote(text)})
			}
		case ast.KindJsxExpression:
			if value := child.Expression(); value != nil {
				if child.AsJsxExpression().DotDotDotToken != nil {
					r.jsxError(child, "spread_child", "native JSX children require an explicit positional value")
					return
				}
				values = append(values, jsxChild{node: value})
			}
		default:
			values = append(values, jsxChild{node: child})
		}
	}
	if len(values) == 0 {
		return
	}
	if explicit {
		r.jsxError(values[0].node, "duplicate_property", "duplicate JSX property children")
		return
	}
	start := astnav.GetStartOfNode(values[0].node, r.original, false)
	end := values[len(values)-1].node.End()
	put := func(text string) { r.write(text, start, end, false) }
	typ := r.jsxChildType(tag)
	var callable, aggregate bool
	if typ != nil {
		typ = r.checker.GetNonNullableType(typ)
		callable = len(r.checker.GetSignaturesOfType(typ, checker.SignatureKindCall)) > 0
		aggregate = typ.IsTupleType() || r.checker.IsArrayLikeType(typ)
	}
	put("children: ")
	suffix := ""
	switch {
	case callable:
		put("(): void => { ")
		suffix = " }"
	case aggregate || len(values) > 1:
		put("[")
		suffix = "]"
	}
	for i, child := range values {
		if i > 0 && !callable {
			put(", ")
		}
		if isJSX(child.node) {
			r.jsxCall(child.node, astnav.GetStartOfNode(child.node, r.original, false))
		} else if child.text != "" {
			span := nodeSpan(r.original, child.node)
			r.write(child.text, span.Start, span.End, false)
		} else {
			r.copyJSX(child.node, astnav.GetStartOfNode(child.node, r.original, false), child.node.End())
		}
		if callable {
			put("; ")
		}
	}
	put(suffix)
}

func (r *sourceRewrite) jsxChildType(tag *ast.Node) *checker.Type {
	signatures := r.checker.GetSignaturesOfType(r.checker.GetTypeAtLocation(tag), checker.SignatureKindCall)
	if len(signatures) != 1 || len(signatures[0].Parameters()) != 1 {
		return nil
	}
	props := r.checker.GetTypeOfSymbol(signatures[0].Parameters()[0])
	return r.checker.GetTypeOfPropertyOfType(props, "children")
}

func nativeJSXText(text string) string {
	lines := strings.Split(strings.ReplaceAll(strings.ReplaceAll(text, "\r\n", "\n"), "\r", "\n"), "\n")
	lastNonblank := -1
	for index, line := range lines {
		if strings.Trim(line, " \t") != "" {
			lastNonblank = index
		}
	}
	var out strings.Builder
	for index, line := range lines {
		if index != 0 {
			line = strings.TrimLeft(line, " \t")
		}
		if index != len(lines)-1 {
			line = strings.TrimRight(line, " \t")
		}
		if line != "" {
			out.WriteString(strings.ReplaceAll(line, "\t", " "))
			if index < lastNonblank {
				out.WriteByte(' ')
			}
		}
	}
	return out.String()
}
