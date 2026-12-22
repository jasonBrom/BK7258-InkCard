//go:build windows && amd64

package main

import (
	"encoding/json"
	"io/fs"
	"os"
	"path"
	"strings"
	"testing"
)

// The Windows bundle only needs the current Vite output and workstation files.
// Keep the build manifest, scratch files and previous versions out of the app.
func TestEmbeddedFrontendInventory(t *testing.T) {
	raw, err := os.ReadFile("frontend/_previous.json")
	if err != nil {
		t.Fatal(err)
	}
	var assets []string
	if err := json.Unmarshal(raw, &assets); err != nil || len(assets) == 0 {
		t.Fatalf("invalid asset inventory: %v", err)
	}
	want := map[string]bool{}
	for _, file := range []string{"index.html", "meter.html", "logo.png", "mark.svg", "WEB_LICENSES.txt", "MiSans-Agreement.pdf"} {
		want["frontend/"+file] = true
	}
	for _, file := range assets {
		if !fs.ValidPath(file) || path.Dir(file) != "assets" {
			t.Fatal("invalid asset path", file)
		}
		want["frontend/"+file] = true
	}
	for _, file := range strings.Fields("actions.js ambient.css ambient.js app.css app.js charts.js diagnose.js groups.js index.html logo.png views.js") {
		want["frontend/lab/"+file] = true
	}
	err = fs.WalkDir(frontend, "frontend", func(name string, entry fs.DirEntry, err error) error {
		if err != nil || entry.IsDir() {
			return err
		}
		if !want[name] {
			t.Errorf("unexpected file embedded in the Windows app: %s", name)
		}
		delete(want, name)
		return nil
	})
	if err != nil {
		t.Fatal(err)
	}
	for name := range want {
		t.Errorf("missing embedded file: %s", name)
	}
}
