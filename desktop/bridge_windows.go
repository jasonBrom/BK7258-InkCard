//go:build windows && amd64

package main

import (
	"context"
	"encoding/base64"
	"encoding/hex"
	"encoding/json"
	"errors"
	"fmt"
	"github.com/egoist/mygo"
	"inkcard.local/studio/internal/device"
	"os"
	"path/filepath"
	"strings"
	"sync"
	"sync/atomic"
	"time"
)

// Only the embedded manager can call these typed methods. A site loaded in
// an ordinary browser never sees the Windows controller or raw COM access.
type Bridge struct {
	lab          *Desktop
	mu           sync.Mutex
	hub          *device.Hub
	code         atomic.Value
	bundle       *device.Bundle
	rehearsed    bool
	progress     atomic.Int64
	fileProgress atomic.Uint64
	transferring atomic.Bool
}

// Allow only the fixed manuals linked by the two local frontends. Never
// forward a device value, user-provided path or arbitrary URI to the shell.
func manualURL(topic string) string {
	const repo = "https://github.com/jasonBrom/BK7258-InkCard"
	const bosch = "https://www.bosch-sensortec.com/software/bme/docs/"
	switch topic {
	case "bosch-coffee":
		return bosch + "overview/getting-started.html"
	case "bosch-record":
		return bosch + "process-steps/record-data.html"
	case "", "/blob/main/docs/home-assistant.md", "/blob/main/docs/lab.md",
		"/blob/main/docs/games.md", "/blob/main/docs/game-prompt.md",
		"/blob/main/docs/firmware.md", "/blob/main/docs/clients.md":
		return repo + topic
	}
	return ""
}

func (b *Bridge) Guide(topic string) (bool, error) {
	url := manualURL(topic)
	if url == "" {
		return false, errors.New("未知文档")
	}
	err := mygo.Shell.OpenExternal(url)
	return err == nil, err
}

func (b *Bridge) close() {
	b.mu.Lock()
	defer b.mu.Unlock()
	if b.hub != nil {
		b.hub.Close()
		b.hub = nil
		b.bundle = nil
		b.rehearsed = false
	}
	b.code.Store("")
}

func (b *Bridge) Navigate(ctx context.Context, lab bool) (bool, error) {
	w := mygo.CallerWindow(ctx)
	if w == nil {
		return false, errors.New("请从管理台进入")
	}
	b.lab.mu.Lock()
	defer b.lab.mu.Unlock()
	if b.lab.busy() || b.transferring.Load() {
		return false, errors.New("请先等待当前传输结束")
	}
	url := "/"
	if lab {
		url = "/lab/"
	} else {
		b.lab.disconnect()
	}
	return true, w.Page().LoadURL(url)
}
func (b *Bridge) Ports() (string, error) {
	list, e := device.CardPorts()
	if e != nil {
		return "", e
	}
	return encode(list)
}
func (b *Bridge) SavedPair() int  { return device.SavedPair() }
func (b *Bridge) Pairing() string { v, _ := b.code.Load().(string); return v }
func (b *Bridge) Progress() int   { return int(b.progress.Load()) }
func (b *Bridge) current() (string, error) {
	if b.hub == nil {
		return "null", nil
	}
	return encode(map[string]any{"slot": b.hub.Slot, "method": b.hub.Method, "target": b.hub.Target})
}
func (b *Bridge) Current() (string, error) {
	b.mu.Lock()
	defer b.mu.Unlock()
	return b.current()
}
func (b *Bridge) Connect(ctx context.Context, raw string) (string, error) {
	var conf struct {
		Method, Target string
		Slot           int
		Pair           bool
	}
	if len(raw) > 1024 || json.Unmarshal([]byte(raw), &conf) != nil {
		return "", errors.New("连接参数不正确")
	}
	b.lab.mu.Lock()
	defer b.lab.mu.Unlock()
	if b.lab.demo || b.lab.usb != nil || b.lab.busy() {
		return "", errors.New("请先断开实验室连接")
	}
	b.mu.Lock()
	defer b.mu.Unlock()
	if b.hub != nil {
		return "", errors.New("请先断开现有连接")
	}
	b.code.Store("")
	defer b.code.Store("")
	t, cancel := context.WithTimeout(ctx, 120*time.Second)
	defer cancel()
	if conf.Pair {
		conf.Slot = 0 // the card assigns the identity after physical confirmation
	}
	h, e := device.OpenHub(t, conf.Method, conf.Target, conf.Slot, conf.Pair, func(s string) { b.code.Store(s) })
	if e != nil {
		return "", e
	}
	b.hub = h
	return b.current()
}
func (b *Bridge) Disconnect() (bool, error) {
	b.lab.mu.Lock()
	defer b.lab.mu.Unlock()
	if b.lab.usb != nil || b.transferring.Load() {
		return false, errors.New("当前连接正在使用")
	}
	b.close()
	return true, nil
}
func (b *Bridge) Frame(ctx context.Context, raw string) (string, error) {
	b.mu.Lock()
	defer b.mu.Unlock()
	if b.hub == nil {
		return "", errors.New("请先连接设备")
	}
	var q device.Frame
	if len(raw) != len(q)*2 {
		return "", errors.New("无效管理帧长度")
	}
	if _, e := hex.Decode(q[:], []byte(raw)); e != nil || (q[0] != 'D' && q[0] != 'J') ||
		(q[0] == 'D' && q[1] > 13 && q[1] != 16 && q[1] != 17 &&
			!(q[1] == 19 && b.hub.Method == "serial" && q[2] <= 2 && q[3] == 1)) || (q[0] == 'J' && (q[1] > 3 || string(q[176:184]) != "INKJOB01")) {
		return "", errors.New("仅支持管理与采集请求")
	}
	t, stop := context.WithTimeout(ctx, 106*time.Second)
	defer stop()
	a, e := b.hub.Exchange(t, q)
	if e != nil {
		return "", e
	}
	return hex.EncodeToString(a[:]), nil
}

// Use a per-call ticket so a slow progress poll cannot report the
// previous file's offset in a new transfer.
func (b *Bridge) FileProgress(ticket uint32) int {
	v := b.fileProgress.Load()
	if ticket == 0 || uint32(v>>32) != ticket {
		return -1
	}
	return int(uint32(v))
}
func (b *Bridge) FileWindow(ctx context.Context, ticket uint32, header, body string) (bool, error) {
	if ticket == 0 || len(header) != 40 || len(body) > base64.StdEncoding.EncodedLen(device.WindowSize) {
		return false, errors.New("文件分块无效")
	}
	var q device.Frame
	if _, e := hex.Decode(q[:20], []byte(header)); e != nil {
		return false, errors.New("文件分块信息错误")
	}
	data, e := base64.StdEncoding.Strict().DecodeString(body)
	if e != nil {
		return false, errors.New("文件分块编码错误")
	}
	b.mu.Lock()
	defer b.mu.Unlock()
	if b.hub == nil {
		return false, errors.New("请先连接卡片")
	}
	b.transferring.Store(true)
	defer b.transferring.Store(false)
	b.fileProgress.Store(0)
	e = b.hub.FileWindow(ctx, q, data, func(pos int) { b.fileProgress.Store(uint64(ticket)<<32 | uint64(pos)) })
	return e == nil, e
}

func (b *Bridge) PickOTA(ctx context.Context) (string, error) {
	paths, e := mygo.Dialog.Open(mygo.OpenDialogOptions{
		Title: "选择显示固件 ota.json", Parent: mygo.CallerWindow(ctx), Filters: []mygo.FileFilter{{Name: "InkCard OTA", Extensions: []string{"json"}}},
	})
	if e != nil {
		return "", e
	}
	if len(paths) != 1 {
		return "null", nil
	}
	pack, e := device.LoadOTA(paths[0])
	if e != nil {
		return "", e
	}
	b.mu.Lock()
	defer b.mu.Unlock()
	b.bundle = &pack
	b.rehearsed = false
	return encode(pack)
}
func (b *Bridge) Update(ctx context.Context, hash string, install bool) (string, error) {
	b.mu.Lock()
	defer b.mu.Unlock()
	if b.hub == nil || (b.hub.Method != "wifi" && b.hub.Method != "bluetooth") {
		return "", errors.New("请先用 Wi-Fi 或蓝牙连接卡片")
	}
	if b.bundle == nil || hash != b.bundle.SHA256 {
		return "", errors.New("固件已更换，请重新选择")
	}
	if install {
		if !b.rehearsed {
			return "", errors.New("请先在这次连接中完成所选固件的传输验证")
		}
		state, e := b.hub.Exchange(ctx, device.Frame{'D'})
		if e != nil || state[0] != 'D' || state[1] != 0 || state[64] != 0 || state[65] != 0 || state[16]&192 != 0 || state[20]&1 == 0 {
			return "", errors.New("请接上 USB 并让设备停在空闲的空气主页")
		}
		v := b.bundle.Version
		button, e := mygo.Dialog.Message(mygo.MessageOptions{
			Title: "确认安装并重启", Parent: mygo.CallerWindow(ctx),
			Message: fmt.Sprintf("将写入 4.%d.%d。请确认固件来源可信，供电保持稳定。校验值前 16 位为 %s。", v>>8&255, v&255, hash[:16]),
			Buttons: []string{"取消", "安装并重启"},
		})
		if e != nil || button.Button != 1 {
			return "", errors.New("未开始安装")
		}
	}
	b.rehearsed = false
	b.progress.Store(0)
	b.transferring.Store(true)
	defer b.transferring.Store(false)
	r, e := b.hub.Update(ctx, b.bundle, install, func(n int) { b.progress.Store(int64(n)) })
	if e != nil {
		return "", e
	}
	b.rehearsed = !install
	return encode(r)
}

func (b *Bridge) Save(ctx context.Context, name, encoded string) (bool, error) {
	if filepath.Base(name) != name || strings.ContainsAny(name, ":/\\") || len(name) > 88 || len(encoded) > 12<<20 {
		return false, errors.New("导出参数无效")
	}
	ext := strings.ToLower(strings.TrimPrefix(filepath.Ext(name), "."))
	switch ext {
	case "png", "bin", "igp", "csv", "txt", "icv", "json", "zip", "bmerawdata", "epub", "mobi", "azw3", "azw", "html", "fb2", "docx", "md", "pdb":
	default:
		return false, errors.New("不支持的文件类型")
	}
	p, e := mygo.Dialog.Save(mygo.SaveDialogOptions{Parent: mygo.CallerWindow(ctx), Title: "保存到本机", DefaultPath: name, Filters: []mygo.FileFilter{{Name: "InkCard", Extensions: []string{ext}}}})
	if e != nil || p == "" {
		return false, e
	}
	if !strings.EqualFold(filepath.Ext(p), "."+ext) {
		return false, errors.New("文件扩展名不符")
	}
	data, e := base64.StdEncoding.DecodeString(encoded)
	if e != nil {
		return false, e
	}
	f, e := os.OpenFile(p, os.O_WRONLY|os.O_CREATE|os.O_EXCL, 0600)
	if e != nil {
		return false, errors.New("文件已存在或无法保存，请使用新文件名")
	}
	if _, e = f.Write(data); e == nil {
		e = f.Sync()
	}
	if err := f.Close(); e == nil {
		e = err
	}
	return e == nil, e
}
