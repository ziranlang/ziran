package main

import (
	"encoding/json"
	"fmt"
	"strings"
)

type Profile struct {
	Name    string `json:"display_name"`
	Age     int    `json:"age,omitempty"`
	Enabled bool   `json:",omitempty"`
	Secret  string `json:"-"`
	hidden  int
}

type Envelope struct {
	User    Profile `json:"user"`
	ID      int     `db:"id" json:"id,string"`
	Comment string  `json:"comment,omitempty"`
}

func main() {
	embedded()
	p := Profile{Name: "<Ada>", Secret: "secret", hidden: 42}
	encoded, err := json.Marshal(p)
	fmt.Println(string(encoded), err == nil)
	fmt.Println(json.Unmarshal([]byte(`{"DISPLAY_NAME":"Go", "Age":3,"enabled":true,"Secret":"x","hidden":10,"unused":[{},4]}`), &p) == nil)
	fmt.Println(p.Name, p.Age, p.Enabled, p.Secret, p.hidden)
	out, oe := json.Marshal(Envelope{User: p, ID: 27})
	fmt.Println(oe == nil, string(out))
	var v Envelope
	fmt.Println(json.Unmarshal(out, &v) == nil, v.ID, v.User.Name, v.Comment == "")
	d := json.NewDecoder(strings.NewReader(`{"user":{"unknown":true,"age":5},"id":"7"} {"user":{"display_name":"next"}}`))
	d.DisallowUnknownFields()
	problem := d.Decode(&v)
	fmt.Println(problem != nil, problem.Error(), v.User.Age, v.ID)
	fmt.Println(d.Decode(&v) == nil, v.User.Name, v.User.Age)
	fmt.Println(json.Unmarshal([]byte(`{"user":{"age":null},"comment":"Hi"}`), &v) == nil, v.User.Age, v.Comment)
}

type Left struct {
	First     string
	Clash     int
	Preferred string
	Hidden    int
}
type Right struct {
	Second string `json:"second"`
	Clash  int
	Named  string `json:"Preferred"`
}
type Joined struct {
	Left
	Right
	Hidden int
	Text   string `json:"str,string"`
	Active bool   "json:\"active,string\""
}

func embedded() {
	var j Joined
	err := json.Unmarshal([]byte(`{"FIRST":"A","second":"B","Clash":9,"Preferred":"C","Hidden":42,"str":"\"Hi\"","active":"true"}`), &j)
	fmt.Println(err == nil, j.Left.First, j.Right.Second, j.Left.Clash, j.Right.Clash, j.Left.Preferred, j.Right.Named, j.Left.Hidden, j.Hidden, j.Text, j.Active)
	data, e := json.Marshal(j)
	fmt.Println(e == nil, string(data))
	var box Envelope
	fmt.Println(json.Unmarshal([]byte(`{"user":{"age":7},"user":{"display_name":"two"}}`), &box) == nil, box.User.Name, box.User.Age)
	fmt.Println(json.Unmarshal([]byte(`{"id":3,"comment":"after"}`), &box) != nil, box.ID, box.Comment)
}
