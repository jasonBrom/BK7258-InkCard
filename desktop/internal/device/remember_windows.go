//go:build windows

package device

import (
	"os"
	"path/filepath"
)

// Share the last successful identity between Studio and InkMeter. The
// single-byte hint is never a credential. USB still verifies the adapter
// identity before opening a legacy connection.
func SavedPair() int {
	id, err := identityPath()
	if err == nil {
		if _, err = os.Stat(id); err == nil {
			b, err := os.ReadFile(filepath.Join(filepath.Dir(id), "meter-slot"))
			if err == nil && len(b) == 1 && b[0] >= '0' && b[0] <= '3' {
				return int(b[0] - '0')
			}
			return -2 // migrate the previous WebView hint if present
		}
	}
	if path, e := pairedPath("controller.pem"); e == nil {
		if _, e = os.Stat(path); e == nil {
			return 4
		}
	}
	return -1
}

func rememberPair(index int) {
	if index < 0 || index > 3 || SavedPair() == index {
		return
	}
	if id, e := identityPath(); e == nil {
		_ = os.WriteFile(filepath.Join(filepath.Dir(id), "meter-slot"), []byte{byte('0' + index)}, 0600)
	}
}
