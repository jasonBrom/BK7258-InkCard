//go:build windows

package main

import (
	"encoding/json"
	"io"
	"math"
	"net/http"
	"strconv"
	"strings"
	"time"
)

// Optional read-only adapter for an already running LibreHardwareMonitor.
// Never start a listener, enable networking, follow redirects or use a proxy.
type hwMonitor struct{ client http.Client }

func localHW() *hwMonitor {
	return &hwMonitor{client: http.Client{Transport: &http.Transport{DisableCompression: true},
		Timeout: 450 * time.Millisecond, CheckRedirect: func(*http.Request, []*http.Request) error { return http.ErrUseLastResponse }}}
}

type sensor struct {
	Text     string
	Value    json.RawMessage
	Children []sensor
}

func temperatures(data []byte) (float64, float64) {
	cpu, gpu := math.NaN(), math.NaN()
	var root sensor
	if len(data) > 1<<20 || json.Unmarshal(data, &root) != nil {
		return cpu, gpu
	}
	var scan func(sensor, int)
	scan = func(n sensor, depth int) {
		if depth > 20 {
			return
		}
		name := strings.ToLower(strings.TrimSpace(n.Text))
		var dest *float64
		switch name {
		case "cpu package", "cpu (tctl/tdie)", "core (tctl/tdie)", "cpu tdie", "cpu die (average)":
			dest = &cpu
		case "gpu core", "gpu temperature":
			dest = &gpu
		}
		if dest != nil {
			var val string
			if json.Unmarshal(n.Value, &val) == nil && strings.HasSuffix(val, "°C") {
				val = strings.ReplaceAll(strings.TrimSpace(strings.TrimSuffix(val, "°C")), ",", ".")
				if x, err := strconv.ParseFloat(val, 64); err == nil && x > 0 && x <= 150 && (math.IsNaN(*dest) || x > *dest) {
					*dest = x
				}
			}
		}
		for _, child := range n.Children {
			scan(child, depth+1)
		}
	}
	scan(root, 0)
	return cpu, gpu
}
func (h *hwMonitor) read() (float64, float64) {
	res, err := h.client.Get("http://127.0.0.1:8085/data.json")
	if err != nil {
		return math.NaN(), math.NaN()
	}
	defer res.Body.Close()
	if res.StatusCode != 200 {
		return math.NaN(), math.NaN()
	}
	b, err := io.ReadAll(io.LimitReader(res.Body, 1<<20+1))
	if err != nil {
		return math.NaN(), math.NaN()
	}
	return temperatures(b)
}
