package main

import (
	"context"
	"encoding/json"
	"inkcard.local/studio/internal/hp"
	"inkcard.local/studio/internal/lab"
	"inkcard.local/studio/internal/model"
	"os"
	"path/filepath"
	"testing"
)

func TestUIFixture(t *testing.T) {
	d, e := newDesktop(t.TempDir())
	if e != nil {
		t.Fatal(e)
	}
	d.demo = true
	h, e := d.action(context.Background(), "home", Request{})
	if e != nil {
		t.Fatal(e)
	}
	home := h.(Home)
	home.Root = "InkCardStudio / Lab"
	home.Port = ""
	home.Tools = Preferences{}
	z, e := hp.Example()
	if e != nil {
		t.Fatal(e)
	}
	f, e := hp.Commissioned()
	if e != nil {
		t.Fatal(e)
	}
	b, e := json.Marshal(map[string]any{"field": f, "home": home, "example": z, "live": Live{Rev: 0}})
	if e != nil {
		t.Fatal(e)
	}
	if path := os.Getenv("INK_UI"); path != "" {
		if e = os.WriteFile(path, b, 0600); e != nil {
			t.Fatal(e)
		}
	}
}
func TestCardWrite(t *testing.T) {
	path := os.Getenv("INK_LOCAL_FIX")
	if path == "" {
		t.Skip("optional interoperability fixture")
	}
	b, e := os.ReadFile(path)
	if e != nil {
		t.Fatal(e)
	}
	if _, e = model.UnpackLocal(b); e != nil {
		t.Fatal(e)
	}
	dir := t.TempDir()
	if _, e = installAt(dir, "BOSCH.BIN", b); e == nil {
		t.Fatal("legacy cannot use ICL1")
	}
	dst := filepath.Join(dir, "GASMODEL.BIN")
	if e = os.WriteFile(dst, []byte("old"), 0600); e != nil {
		t.Fatal(e)
	}
	z, e := installAt(dir, "GASMODEL.BIN", b)
	if e != nil || !lab.EqualFile(dst, b) || !lab.EqualFile(z.Backup, []byte("old")) {
		t.Fatal(z, e)
	}
	b[336] ^= 1
	if _, e = installAt(dir, "GASMODEL.BIN", b); e == nil {
		t.Fatal("CRC")
	}
	b[336] ^= 1
	if !lab.EqualFile(dst, b) {
		t.Fatal("previous active was damaged")
	}
}
