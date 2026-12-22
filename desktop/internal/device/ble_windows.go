//go:build windows

package device

import (
	"bufio"
	"context"
	"encoding/base64"
	"errors"
	"io"
	"os"
	"os/exec"
	"path/filepath"
	"strings"
	"syscall"
	"time"
)

type blePipe struct {
	cmd  *exec.Cmd
	in   io.WriteCloser
	out  *bufio.Reader
	dead bool
}

func startBLE(ctx context.Context) (*blePipe, error) {
	exe, err := os.Executable()
	if err != nil {
		return nil, err
	}
	return openBLE(ctx, filepath.Join(filepath.Dir(exe), "InkBle.exe"))
}
func openBLE(ctx context.Context, exe string) (*blePipe, error) {
	cmd := exec.Command(exe)
	cmd.SysProcAttr = &syscall.SysProcAttr{HideWindow: true}
	w, e := cmd.StdinPipe()
	if e != nil {
		return nil, e
	}
	r, e := cmd.StdoutPipe()
	if e != nil {
		return nil, e
	}
	if e = cmd.Start(); e != nil {
		return nil, errors.New("缺少蓝牙适配器，请把 InkBle.exe 放在主程序旁")
	}
	p := &blePipe{cmd: cmd, in: w, out: bufio.NewReaderSize(r, 1024)}
	s, e := p.read(ctx, 33*time.Second)
	if e != nil || s != "INKBLE1" {
		p.close()
		if e != nil {
			return nil, e
		}
		return nil, errors.New("Windows 蓝牙未就绪")
	}
	return p, nil
}
func (p *blePipe) read(ctx context.Context, limit time.Duration) (string, error) {
	ch := make(chan string, 1)
	go func() {
		text, e := p.out.ReadString('\n')
		if e != nil || len(text) > 350 {
			ch <- ""
			return
		}
		ch <- strings.TrimSpace(text)
	}()
	t := time.NewTimer(limit)
	defer t.Stop()
	select {
	case s := <-ch:
		if s != "" && !strings.HasPrefix(s, "ERR ") {
			return s, nil
		}
		switch s {
		case "ERR multiple":
			return "", errors.New("同时发现多台卡片，请只让目标设备进入管理窗口")
		case "ERR not-found":
			return "", errors.New("没有发现 InkCard，请在卡片设置中打开设备管理，再检查电脑蓝牙")
		}
		return "", errors.New("蓝牙连接中断，请回到设备管理重新连接")
	case <-ctx.Done():
		p.close()
		return "", ctx.Err()
	case <-t.C:
		p.close()
		return "", errors.New("等待蓝牙应答超时，请重新连接")
	}
}
func (p *blePipe) packet(ctx context.Context, raw []byte, first bool, timeout time.Duration) ([]byte, error) {
	if p.dead {
		return nil, errors.New("蓝牙已断开")
	}
	if first {
		timeout = 12 * time.Second
	}
	if _, err := io.WriteString(p.in, base64.StdEncoding.EncodeToString(raw)+"\n"); err != nil {
		return nil, err
	}
	s, err := p.read(ctx, timeout)
	if err != nil {
		return nil, err
	}
	return base64.StdEncoding.DecodeString(s)
}
func (p *blePipe) close() {
	if p.dead {
		return
	}
	p.dead = true
	p.in.Close()
	wait := make(chan struct{})
	go func() { p.cmd.Wait(); close(wait) }()
	select {
	case <-wait:
	case <-time.After(time.Second):
		p.cmd.Process.Kill()
		<-wait
	}
}
