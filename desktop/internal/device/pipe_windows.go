//go:build windows

package device

// The optional local logger keeps its ordinary filtered measurements while
// passing the authenticated InkCard framing to exactly one desktop client.
import (
	"errors"
	"fmt"
	"golang.org/x/sys/windows"
	"io"
	"os"
	"regexp"
	"time"
)

type relay struct{ h windows.Handle }

func shared(name string) (io.ReadWriteCloser, error) {
	if !regexp.MustCompile(`^COM[1-9][0-9]{0,4}$`).MatchString(name) {
		return nil, errors.New("串口名无效")
	}
	var sid uint32
	if e := windows.ProcessIdToSessionId(uint32(os.Getpid()), &sid); e != nil {
		return nil, e
	}
	path, e := windows.UTF16PtrFromString(fmt.Sprintf(`\\.\pipe\InkCard-Air-1-%d-%s`, sid, name))
	if e != nil {
		return nil, e
	}
	h, e := windows.CreateFile(path, windows.GENERIC_READ|windows.GENERIC_WRITE, 0, nil, windows.OPEN_EXISTING, windows.SECURITY_SQOS_PRESENT|windows.SECURITY_ANONYMOUS, 0)
	if e != nil {
		return nil, e
	}
	flags := uint32(windows.PIPE_NOWAIT)
	if e := windows.SetNamedPipeHandleState(h, &flags, nil, nil); e != nil {
		windows.CloseHandle(h)
		return nil, e
	}
	return &relay{h: h}, nil
}
func (p *relay) Read(b []byte) (int, error) {
	var n uint32
	e := windows.ReadFile(p.h, b, &n, nil)
	if errors.Is(e, windows.ERROR_NO_DATA) {
		time.Sleep(8 * time.Millisecond)
		return 0, nil
	}
	if n == 0 && e == nil {
		time.Sleep(8 * time.Millisecond)
	}
	return int(n), e
}
func (p *relay) Write(b []byte) (int, error) {
	var n uint32
	e := windows.WriteFile(p.h, b, &n, nil)
	return int(n), e
}
func (p *relay) Close() error { return windows.CloseHandle(p.h) }
