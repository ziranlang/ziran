package main

import (
	"bytes"
	"fmt"
	"io"
	"strings"
)

type sink struct{ Data []byte }

func (s sink) WriteAt(p []byte, off int64) (int, error) { return copy(s.Data[off:], p), nil }
func send(w *io.PipeWriter)                             { io.WriteString(w, "pipe"); w.Close() }
func main() {
	base := bytes.NewReader([]byte("abcdef"))
	section := io.NewSectionReader(base, 1, 3)
	reader := io.MultiReader(section, strings.NewReader("XYZ"))
	dst := bytes.NewBufferString("out:")
	tee := io.TeeReader(reader, dst)
	p := make([]byte, 4)
	n, err := io.ReadFull(tee, p)
	fmt.Println(n, err == nil, string(p), dst.String())
	m, short := io.ReadAtLeast(tee, p, 3)
	fmt.Println(m, short.Error(), string(p[:m]))
	closer := io.NopCloser(io.LimitReader(strings.NewReader("12345"), 3))
	text, e := io.ReadAll(closer)
	fmt.Println(string(text), e == nil, closer.Close() == nil)
	second := bytes.NewBuffer([]byte{})
	writers := io.MultiWriter(dst, second)
	io.WriteString(writers, "!")
	i, ok := io.Copy(writers, strings.NewReader("abc"))
	j, bad := io.CopyN(writers, strings.NewReader("de"), 3)
	k, good := io.CopyBuffer(second, strings.NewReader("xyz"), make([]byte, 2))
	fmt.Println(i, ok == nil, j, bad.Error(), k, good == nil, dst.String(), second.String())
	s := sink{Data: []byte("......")}
	at := io.NewOffsetWriter(s, 2)
	at.Write([]byte("Go"))
	at.WriteAt([]byte("!"), 2)
	fmt.Println(string(s.Data))
	r, w := io.Pipe()
	go send(w)
	body, readErr := io.ReadAll(r)
	fmt.Println(string(body), readErr == nil)
	r.Close()
}
