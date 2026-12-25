//go:build windows && amd64

package main

import (
	"net/url"
	"testing"
)

func TestGuideTargets(t *testing.T) {
	for _, k := range []string{"", "/blob/main/docs/lab.md", "/blob/main/docs/clients.md", "bosch-coffee", "bosch-record"} {
		u, err := url.Parse(manualURL(k))
		if err != nil || u.Scheme != "https" || (u.Host != "github.com" && u.Host != "www.bosch-sensortec.com") {
			t.Fatal("invalid guide", k)
		}
	}
	for _, k := range []string{"file:///bad", "https://example.org/", "//example.org/", "bosch-record#url", "/blob/main/docs/../../bin", "/blob/main/docs/lab.md?data", " /blob/main/docs/lab.md"} {
		if manualURL(k) != "" {
			t.Fatal("unexpected manual", k)
		}
	}
}
