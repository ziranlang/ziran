package main

import (
	"bytes"
	"context"
	"encoding/json"
	"fmt"
	"go/ast"
	"go/constant"
	"go/token"
	"go/types"
	"os"
	"os/exec"
	"path"
	"path/filepath"
	"slices"
	"strconv"
	"strings"
	"time"
	"unicode"
	"unicode/utf8"
)

type checkedEmbed struct {
	spec     *ast.ValueSpec
	comments []*ast.Comment
	patterns []string
}

func embedDirective(comment *ast.Comment) (string, bool) {
	text, ok := strings.CutPrefix(comment.Text, "//go:embed")
	if !ok || text != "" && text[0] != ' ' && text[0] != '\t' {
		return "", false
	}
	return strings.TrimSpace(text), true
}

func embedPatterns(text string) ([]string, error) {
	var result []string
	for text = strings.TrimSpace(text); text != ""; text = strings.TrimSpace(text) {
		var pattern string
		switch text[0] {
		case '"', '`':
			quote := text[0]
			end := 1
			for end < len(text) {
				if quote == '"' && text[end] == '\\' {
					end += 2
					continue
				}
				if text[end] == quote {
					break
				}
				end++
			}
			if end >= len(text) {
				return nil, fmt.Errorf("unterminated quoted embed pattern")
			}
			var err error
			pattern, err = strconv.Unquote(text[:end+1])
			if err != nil {
				return nil, err
			}
			text = text[end+1:]
			if text != "" {
				r, _ := utf8.DecodeRuneInString(text)
				if !unicode.IsSpace(r) {
					return nil, fmt.Errorf("quoted embed patterns must be separated by whitespace")
				}
			}
		default:
			end := strings.IndexFunc(text, unicode.IsSpace)
			if end < 0 {
				end = len(text)
			}
			pattern, text = text[:end], text[end:]
		}
		result = append(result, pattern)
	}
	if len(result) == 0 {
		return nil, fmt.Errorf("go:embed requires at least one pattern")
	}
	return result, nil
}

func embedPatternContains(pattern, name string) bool {
	pattern, all := strings.CutPrefix(pattern, "all:")
	if ok, _ := path.Match(pattern, name); ok {
		return true
	}
	for offset := strings.IndexByte(name, '/'); offset >= 0; {
		directory := name[:offset]
		if ok, _ := path.Match(pattern, directory); ok {
			hidden := false
			for _, element := range strings.Split(name[offset+1:], "/") {
				if strings.HasPrefix(element, ".") || strings.HasPrefix(element, "_") {
					hidden = true
					break
				}
			}
			if all || !hidden {
				return true
			}
		}
		next := strings.IndexByte(name[offset+1:], '/')
		if next < 0 {
			break
		}
		offset += next + 1
	}
	return false
}

func (c *converter) embedSelection(files []*ast.File) ([]string, error) {
	var paths []string
	for _, file := range files {
		name, err := filepath.Abs(c.fset.File(file.Pos()).Name())
		if err != nil {
			return nil, err
		}
		paths = append(paths, name)
	}
	slices.Sort(paths)
	directory := filepath.Dir(paths[0])
	mode := "off"
	for current := directory; ; current = filepath.Dir(current) {
		if _, err := os.Stat(filepath.Join(current, "go.mod")); err == nil {
			mode = "on"
			break
		}
		if filepath.Dir(current) == current {
			break
		}
	}
	args := []string{"list", "-json"}
	if mode == "on" {
		args = append(args, "-mod=readonly")
	}
	if c.buildTags != "" {
		args = append(args, "-tags="+c.buildTags)
	}
	args = append(args, paths...)
	ctx, cancel := context.WithTimeout(context.Background(), 2*time.Minute)
	defer cancel()
	command := exec.CommandContext(ctx, "go", args...)
	command.Dir = directory
	command.Env = append(os.Environ(), "GOOS="+c.buildProfile.GOOS, "GOARCH="+c.buildProfile.GOARCH, "GO111MODULE="+mode, "GOTOOLCHAIN=local", "GOWORK=off", "GOPROXY=off", "GOSUMDB=off", "GOFLAGS=", "CGO_ENABLED=0")
	var stderr bytes.Buffer
	command.Stderr = &stderr
	output, err := command.Output()
	if err != nil {
		return nil, fmt.Errorf("Go embed selection failed: %v\n%s", err, strings.TrimSpace(stderr.String()))
	}
	var selected struct{ EmbedFiles []string }
	if err := json.Unmarshal(output, &selected); err != nil {
		return nil, err
	}
	return selected.EmbedFiles, nil
}

func (c *converter) prepareEmbeds() error {
	c.embedComments = make(map[*ast.Comment]bool)
	c.embedBytes = make(map[ast.Expr][]byte)
	packages := []*types.Package{c.pkg}
	if c.dependencies != nil {
		for pkg := range c.dependencies.files {
			packages = append(packages, pkg)
		}
	}
	slices.SortFunc(packages, func(a, b *types.Package) int { return strings.Compare(a.Path(), b.Path()) })
	for _, pkg := range packages {
		files := c.files
		if pkg != c.pkg {
			files = c.dependencies.files[pkg]
		}
		var embeds []checkedEmbed
		for _, file := range files {
			imported := false
			for _, spec := range file.Imports {
				if name, err := strconv.Unquote(spec.Path.Value); err == nil && name == "embed" {
					imported = true
				}
			}
			for _, decl := range file.Decls {
				group, ok := decl.(*ast.GenDecl)
				if !ok {
					continue
				}
				for _, item := range group.Specs {
					spec, ok := item.(*ast.ValueSpec)
					if !ok {
						continue
					}
					var comments []*ast.Comment
					docs := []*ast.CommentGroup{spec.Doc}
					if len(group.Specs) == 1 && !group.Lparen.IsValid() {
						docs = append(docs, group.Doc)
					}
					seen := make(map[*ast.Comment]bool)
					for _, doc := range docs {
						if doc != nil {
							for _, comment := range doc.List {
								if _, ok := embedDirective(comment); ok && !seen[comment] {
									comments = append(comments, comment)
									seen[comment] = true
								}
							}
						}
					}
					if len(comments) == 0 {
						continue
					}
					if group.Tok != token.VAR || len(spec.Names) != 1 || len(spec.Values) != 0 || spec.Type == nil || !imported {
						return c.unsupported(comments[0], "go:embed requires one explicitly typed package variable without an initializer and an embed import")
					}
					typ := types.Unalias(c.object(spec.Names[0]).Type())
					if named, ok := typ.(*types.Named); ok && named.Obj().Pkg() != nil && named.Obj().Pkg().Path() == "embed" && named.Obj().Name() == "FS" {
						return c.unsupported(comments[0], "embed.FS requires checked file-system interface calls, PathError and time.Time support")
					}
					valid := false
					if basic, ok := typ.Underlying().(*types.Basic); ok && basic.Kind() == types.String {
						valid = true
					}
					if slice, ok := typ.Underlying().(*types.Slice); ok {
						if basic, ok := slice.Elem().Underlying().(*types.Basic); ok && basic.Kind() == types.Uint8 {
							valid = true
						}
					}
					if !valid {
						return c.unsupported(comments[0], "go:embed variable must have type string, []byte or embed.FS")
					}
					item := checkedEmbed{spec: spec, comments: comments}
					for _, comment := range comments {
						text, _ := embedDirective(comment)
						patterns, err := embedPatterns(text)
						if err != nil {
							return c.unsupported(comment, err.Error())
						}
						item.patterns = append(item.patterns, patterns...)
					}
					embeds = append(embeds, item)
				}
			}
			for _, doc := range file.Comments {
				for _, comment := range doc.List {
					if _, ok := embedDirective(comment); ok {
						found := false
						for _, item := range embeds {
							if slices.Contains(item.comments, comment) {
								found = true
								break
							}
						}
						if !found {
							return c.unsupported(comment, "misplaced go:embed directive")
						}
					}
				}
			}
		}
		if len(embeds) == 0 {
			continue
		}
		selected, err := c.embedSelection(files)
		if err != nil {
			return located("go2zi.embed", c.fset.Position(embeds[0].comments[0].Pos()), err.Error())
		}
		var initializers []*types.Initializer
		for _, item := range embeds {
			var matches []string
			for _, name := range selected {
				for _, pattern := range item.patterns {
					if embedPatternContains(pattern, name) {
						matches = append(matches, name)
						break
					}
				}
			}
			if len(matches) != 1 {
				return c.unsupported(item.comments[0], fmt.Sprintf("go:embed string or byte-slice variable requires exactly one file; patterns %q matched %d", item.patterns, len(matches)))
			}
			data, err := os.ReadFile(filepath.Join(filepath.Dir(c.fset.File(item.spec.Pos()).Name()), filepath.FromSlash(matches[0])))
			if err != nil {
				return located("go2zi.embed", c.fset.Position(item.comments[0].Pos()), err.Error())
			}
			obj := c.object(item.spec.Names[0]).(*types.Var)
			var value ast.Expr
			if _, ok := obj.Type().Underlying().(*types.Basic); ok {
				literal := &ast.BasicLit{ValuePos: item.spec.Pos(), Kind: token.STRING, Value: strconv.Quote(string(data))}
				c.info.Types[literal] = types.TypeAndValue{Type: obj.Type(), Value: constant.MakeString(string(data))}
				value = literal
			} else {
				call := &ast.CallExpr{Fun: &ast.Ident{Name: "go_embedded_bytes", NamePos: item.spec.Pos()}, Lparen: item.spec.Pos(), Rparen: item.spec.Pos()}
				c.info.Types[call] = types.TypeAndValue{Type: obj.Type()}
				c.embedBytes[call] = data
				value = call
			}
			item.spec.Values = []ast.Expr{value}
			initializers = append(initializers, &types.Initializer{Lhs: []*types.Var{obj}, Rhs: value})
			for _, comment := range item.comments {
				c.embedComments[comment] = true
			}
		}
		if pkg == c.pkg {
			c.nativeInitOrder = append(initializers, c.nativeInitOrder...)
		} else {
			c.dependencies.initializers[pkg] = append(initializers, c.dependencies.initializers[pkg]...)
		}
	}
	return nil
}

func (c *converter) embeddedBytesValue(node ast.Expr, data []byte) string {
	if c.managed == nil || c.managed.frame == nil {
		return c.fail(node, "embedded byte slices require an owned initialization context")
	}
	typ := c.info.TypeOf(node)
	helper := c.fresh("GoEmbeddedBytes_")
	text := &ast.BasicLit{ValuePos: node.Pos(), Kind: token.STRING, Value: strconv.Quote(string(data))}
	c.info.Types[text] = types.TypeAndValue{Type: types.Typ[types.String], Value: constant.MakeString(string(data))}
	literal := c.expr(text)
	body := fmt.Sprintf("%s :: (execution: *GoManagedExecution) -> %s {\n source: string=%s\n bytes:=GoSliceMake(*execution.gc,GoLayoutBytes(*execution.gc),%d,%d,1)\n data:=cast(*u8)bytes.data\n for i: cast(s64)0..%d {data[i]=source[i]}\n result: %s=%s\n return result\n}\n", helper, c.typename(typ, node), literal, len(data), len(data), len(data)-1, c.typename(typ, node), nativeSliceResult("bytes", "u8"))
	c.active.externs = append(c.active.externs, body)
	return c.managedRoot(helper+"(__go_execution)", typ)
}
