//go:build windows

package device

import (
	"bytes"
	"context"
	"crypto/cipher"
	"crypto/ecdh"
	"crypto/rand"
	"crypto/sha256"
	"encoding/binary"
	"errors"
	"fmt"
	"io"
	"net"
	"net/netip"
	"os"
	"path/filepath"
	"strings"
	"sync"
	"time"
	"unsafe"

	"go.bug.st/serial"
	"go.bug.st/serial/enumerator"
	"golang.org/x/sys/windows"
)

// Link 2 adds one comparison-code enrollment session and up to four
// stored identities. The legacy local installation is never overwritten.
type Hub struct {
	mu             sync.Mutex
	Method, Target string
	direct         bool
	identified     bool
	Slot           int
	key            *ecdh.PrivateKey
	uart           io.ReadWriteCloser
	ble            *blePipe
	stream         *lanSession
	last           uint32
	op, typ, file  byte
	size, crc      uint32
}

type Port struct {
	Name  string
	Known bool
}

func CardPorts() ([]Port, error) {
	known, _ := PairedPort()
	ports, err := enumerator.GetDetailedPortsList()
	if err != nil {
		return nil, errors.New("无法枚举 USB 设备")
	}
	out := []Port{}
	for _, p := range ports {
		if p.IsUSB && strings.EqualFold(p.VID, "1A86") && strings.EqualFold(p.PID, "55D3") {
			out = append(out, Port{p.Name, p.Name == known})
		}
	}
	return out, nil
}

func identityPath() (string, error) {
	d, e := os.UserConfigDir()
	if e != nil {
		return "", e
	}
	return filepath.Join(d, "InkCard", "controller.dpapi"), nil
}
func protectController(raw []byte, protect bool) ([]byte, error) {
	if len(raw) == 0 || len(raw) > 4096 {
		return nil, errors.New("授权文件长度异常")
	}
	in := windows.DataBlob{Size: uint32(len(raw)), Data: &raw[0]}
	out := windows.DataBlob{}
	var err error
	if protect {
		err = windows.CryptProtectData(&in, nil, nil, 0, nil, windows.CRYPTPROTECT_UI_FORBIDDEN, &out)
	} else {
		err = windows.CryptUnprotectData(&in, nil, nil, 0, nil, windows.CRYPTPROTECT_UI_FORBIDDEN, &out)
	}
	if err != nil {
		return nil, errors.New("Windows 未能访问本用户的配对身份")
	}
	defer windows.LocalFree(windows.Handle(unsafe.Pointer(out.Data)))
	data := unsafe.Slice(out.Data, int(out.Size))
	defer clear(data)
	return bytes.Clone(data), nil
}
func readController(create bool) (*ecdh.PrivateKey, error) {
	path, e := identityPath()
	if e != nil {
		return nil, e
	}
	blob, e := os.ReadFile(path)
	if e == nil {
		data, err := protectController(blob, false)
		if err != nil {
			return nil, err
		}
		defer clear(data)
		return ecdh.P256().NewPrivateKey(data)
	}
	if !os.IsNotExist(e) || !create {
		return nil, errors.New("本机还没有管理授权，请先配对")
	}
	key, e := ecdh.P256().GenerateKey(rand.Reader)
	if e != nil {
		return nil, e
	}
	src := key.Bytes()
	defer clear(src)
	enc, e := protectController(src, true)
	if e != nil {
		return nil, e
	}
	if e = os.MkdirAll(filepath.Dir(path), 0700); e != nil {
		return nil, e
	}
	tmp, e := os.CreateTemp(filepath.Dir(path), "ink-*.tmp")
	if e != nil {
		return nil, e
	}
	defer os.Remove(tmp.Name())
	if _, e = tmp.Write(enc); e == nil {
		e = tmp.Sync()
	}
	if closeErr := tmp.Close(); e == nil {
		e = closeErr
	}
	if e != nil {
		return nil, e
	}
	from, e := windows.UTF16PtrFromString(tmp.Name())
	if e != nil {
		return nil, e
	}
	to, e := windows.UTF16PtrFromString(path)
	if e != nil {
		return nil, e
	}
	if e = windows.MoveFile(from, to); e != nil {
		return nil, e
	}
	return readController(false)
}

func localAddress(host string) bool {
	addr, e := netip.ParseAddr(host)
	return e == nil && addr.Is4() && addr.IsPrivate()
}

// Native transports are intentionally limited to the installed adapter and
// card's local Wi-Fi port. The WebView cannot supply a COM command, URL,
// program name or a filesystem path to the protocol.
func OpenHub(ctx context.Context, method, target string, slot int, pair bool, show func(string)) (*Hub, error) {
	if slot < 0 || slot > 4 {
		return nil, errors.New("请重新配对")
	}
	if pair {
		slot = 0
	}
	h := &Hub{Method: method, Target: target, Slot: slot}
	var err error
	if slot == 4 {
		h.key, err = controller()
	} else {
		h.key, err = readController(pair)
	}
	if err != nil {
		return nil, err
	}
	switch method {
	case "serial":
		ports, e := CardPorts()
		if e != nil {
			return nil, e
		}
		ok := false
		for _, p := range ports {
			if p.Name == target && (slot != 4 || p.Known) {
				ok = true
			}
		}
		if !ok {
			return nil, errors.New("未找到所选 InkCard，请检查 USB 数据线和授权方式")
		}
		p, e := serial.Open(target, &serial.Mode{BaudRate: 115200, DataBits: 8, StopBits: serial.OneStopBit, Parity: serial.NoParity, InitialStatusBits: &serial.ModemOutputBits{}})
		if e != nil {
			if slot == 4 {
				if s, j := shared(target); j == nil {
					h.uart = s
					break
				}
			}
			return nil, errors.New("无法打开串口，请关闭正在使用它的程序")
		}
		if p.SetReadTimeout(110*time.Millisecond) != nil || p.ResetInputBuffer() != nil {
			p.Close()
			return nil, errors.New("无法初始化卡片串口")
		}
		h.uart = p
	case "wifi":
		if !localAddress(target) {
			return nil, errors.New("请输入卡片状态页的局域网 IPv4 地址")
		}
	case "bluetooth":
		h.ble, err = startBLE(ctx)
		if err != nil {
			return nil, err
		}
		h.Target = "InkCard"
	default:
		return nil, errors.New("不支持的连接方式")
	}
	if pair {
		var d Frame
		copy(d[:], "PAIR-LINK-2")
		reply, e := h.exchange(ctx, d, true, show)
		if e != nil {
			h.Close()
			return nil, e
		}
		if reply[0] != 'P' || reply[1] != 0 || reply[2] > 3 {
			h.Close()
			if reply[1] == 13 {
				return nil, errors.New("配对已满。请在卡片「连接设备」中忘记所有配对设备后重试")
			}
			return nil, errors.New("请在卡片上打开「连接设备」并核对六位数")
		}
		h.Slot = int(reply[2])
		rememberPair(h.Slot)
	}
	return h, nil
}
func (h *Hub) Close() error {
	h.mu.Lock()
	defer h.mu.Unlock()
	h.key = nil
	if h.uart != nil {
		h.uart.Close()
		h.uart = nil
	}
	if h.ble != nil {
		h.ble.close()
		h.ble = nil
	}
	h.endStream()
	return nil
}
func (h *Hub) endStream() {
	if h.stream != nil {
		h.stream.conn.Close()
		h.stream = nil
	}
}
func (h *Hub) hello(pair bool) []byte {
	if pair {
		return append([]byte("IC2P"), h.key.PublicKey().Bytes()...)
	}
	if h.Slot == 4 {
		return []byte("ICM1")
	}
	return []byte{'I', 'C', '2', byte('0' + h.Slot)}
}

func (h *Hub) derive(hello, ack []byte, show func(string)) (cipher.AEAD, error) {
	if len(ack) != 69 || !bytes.Equal(ack[:4], hello[:4]) {
		return nil, errors.New("卡片握手类型异常")
	}
	if show != nil && len(hello) == 69 {
		peer, e := ecdh.P256().NewPublicKey(ack[4:])
		if e != nil {
			return nil, e
		}
		shared, e := h.key.ECDH(peer)
		if e != nil {
			return nil, e
		}
		sum := sha256.New()
		sum.Write([]byte{1})
		sum.Write(shared)
		clear(shared)
		sum.Write(hello[4:])
		sum.Write(ack[4:])
		show(fmt.Sprintf("%06d", binary.BigEndian.Uint32(sum.Sum(nil))%1000000))
	}
	return deriveChannel(h.key, ack[4:])
}

func (h *Hub) usbPacket(ctx context.Context, raw []byte, first bool, timeout time.Duration) ([]byte, error) {
	send := func(line string) error {
		if ctx.Err() != nil {
			return ctx.Err()
		}
		n, err := io.WriteString(h.uart, line+"\r\n")
		if n != len(line)+2 || err != nil {
			return errors.New("串口发送失败")
		}
		return pause(ctx, 46*time.Millisecond)
	}
	if first {
		if e := send(""); e != nil {
			return nil, e
		}
		suffix := ""
		if len(raw) == 69 {
			for p := 4; p < len(raw); p += 32 {
				if e := send(fmt.Sprintf("ap_cmd inkmu.p%d%x", (p-4)/32, raw[p:min(p+32, len(raw))])); e != nil {
					return nil, e
				}
			}
			suffix = "p"
		} else if raw[3] != '1' || raw[2] != 'M' {
			suffix = string(raw[3])
		}
		if e := send("ap_cmd inkmu.h" + suffix); e != nil {
			return nil, e
		}
		return receiveWithin(ctx, h.uart, 'H', 69, 8*time.Second)
	}
	for p := 0; p < len(raw); p += 32 {
		if e := send(fmt.Sprintf("ap_cmd inkmu.%d%x", p/32, raw[p:min(len(raw), p+32)])); e != nil {
			return nil, e
		}
	}
	return receiveWithin(ctx, h.uart, 'R', 208, timeout)
}

// Only replay pure queries and position-checked data blocks. A missing
// receipt for a commit, action, reset, pairing or job start is ambiguous.
func retryableRead(q Frame) bool {
	if q[0] == 'J' {
		return q[1] == 0 || q[1] == 3
	}
	return q[0] == 'D' && (q[1] == 0 || q[1] == 3 || q[1] == 5 || q[1] == 8 || q[1] == 12 || q[1] == 17 || q[1] == 20 || (q[1] == 19 && q[2] == 0 && q[3] == 1))
}
func (h *Hub) Exchange(ctx context.Context, q Frame) (Frame, error) {
	h.mu.Lock()
	defer h.mu.Unlock()
	out, err := h.exchange(ctx, q, false, nil)
	if h.Method == "serial" && retryableRead(q) {
		for i := 0; i < 2 && errors.Is(err, incompleteResponse); i++ {
			if e := pause(ctx, time.Duration(350+i*1450)*time.Millisecond); e != nil {
				return Frame{}, e
			}
			out, err = h.exchange(ctx, q, false, nil)
		}
	}
	if err == nil && q[0] == 'D' && q[1] == 0 && out[0] == 'D' && out[1] == 0 && out[2] == 0 && out[3] == 1 {
		// On a verified snapshot we may migrate a pre-4.1 WebView hint to
		// InkMeter. Never update a hint on a failed connection attempt.
		if !h.identified {
			rememberPair(h.Slot)
			h.identified = true
		}
		h.direct = out[17]&32 != 0
	}
	return out, err
}
func (h *Hub) exchange(ctx context.Context, q Frame, pair bool, show func(string)) (Frame, error) {
	var reply Frame
	if h.key == nil {
		return reply, errors.New("请先连接卡片")
	}
	if !pair && q[0] != 'D' && q[0] != 'J' && q[0] != 'A' && q[0] != 'L' {
		return reply, errors.New("仅允许设备管理和气体实验通道")
	}
	timeout := 15 * time.Second
	if q[0] == 'D' && (q[1] == 6 || q[1] == 7 || q[1] == 13 || q[1] == 16 || (q[1] == 1 && (q[2] == 15 || q[2] == 19 || q[2] == 20 || q[2] == 22))) {
		timeout = 98 * time.Second
	}
	if pair {
		timeout = 74 * time.Second
	}
	if h.Method == "wifi" {
		return h.lanFrame(ctx, q, pair, show, timeout)
	}
	transfer := h.usbPacket
	if h.ble != nil {
		transfer = h.ble.packet
	}
	hello := h.hello(pair)
	ack, e := transfer(ctx, hello, true, timeout)
	if e != nil {
		return reply, e
	}
	g, e := h.derive(hello, ack, show)
	if e != nil {
		return reply, e
	}
	nonce := [12]byte{'C'}
	result, e := transfer(ctx, g.Seal(nil, nonce[:], q[:], nil), false, timeout)
	if e != nil {
		return reply, e
	}
	nonce[0] = 'S'
	plain, e := g.Open(nil, nonce[:], result, nil)
	if e != nil || len(plain) != 192 {
		return reply, errors.New("卡片应答校验失败，请确认选中的卡片或重新配对")
	}
	copy(reply[:], plain)
	return reply, nil
}

type lanSession struct {
	conn net.Conn
	g    cipher.AEAD
	seq  uint32
}

func exactWrite(conn net.Conn, b []byte) error {
	n, e := conn.Write(b)
	if e != nil {
		return e
	}
	if n != len(b) {
		return io.ErrShortWrite
	}
	return nil
}
func (h *Hub) lanConnect(ctx context.Context, pair bool, show func(string)) (*lanSession, error) {
	d := net.Dialer{Timeout: 6 * time.Second}
	conn, e := d.DialContext(ctx, "tcp4", net.JoinHostPort(h.Target, "7259"))
	if e != nil {
		return nil, errors.New("卡片不可达，请确认同一局域网、地址与访客隔离设置")
	}
	conn.SetDeadline(time.Now().Add(8 * time.Second))
	hello := h.hello(pair)
	ack := make([]byte, 69)
	e = exactWrite(conn, hello)
	if e == nil {
		_, e = io.ReadFull(conn, ack)
	}
	if e != nil {
		conn.Close()
		return nil, errors.New("卡片握手未完成，请在卡片上打开「连接设备」后重试")
	}
	g, e := h.derive(hello, ack, show)
	if e != nil {
		conn.Close()
		return nil, e
	}
	return &lanSession{conn: conn, g: g}, nil
}
func (h *Hub) lanFrame(ctx context.Context, q Frame, pair bool, show func(string), timeout time.Duration) (Frame, error) {
	var answer Frame
	bulk := !pair && q[0] == 'D' && (q[1] == 5 || q[1] == 8)
	pos, size, crc := le.Uint32(q[4:]), le.Uint32(q[8:]), le.Uint32(q[12:])
	if !bulk || pos != h.last || q[1] != h.op || q[2] != h.typ || q[3] != h.file || size != h.size || crc != h.crc {
		h.endStream()
	}
	sock := h.stream
	h.stream = nil
	if sock == nil {
		var e error
		sock, e = h.lanConnect(ctx, pair, show)
		if e != nil {
			return answer, e
		}
	}
	defer func() {
		if h.stream == nil {
			sock.conn.Close()
		}
	}()
	if bulk {
		q[0] = 'X'
	}
	sock.conn.SetDeadline(time.Now().Add(timeout))
	nonce := [12]byte{'C'}
	binary.BigEndian.PutUint32(nonce[8:], sock.seq)
	if e := exactWrite(sock.conn, sock.g.Seal(nil, nonce[:], q[:], nil)); e != nil {
		return answer, e
	}
	var body [208]byte
	if _, e := io.ReadFull(sock.conn, body[:]); e != nil {
		return answer, e
	}
	nonce[0] = 'S'
	plain, e := sock.g.Open(nil, nonce[:], body[:], nil)
	if e != nil || len(plain) != 192 {
		return answer, errors.New("局域网应答未通过校验")
	}
	copy(answer[:], plain)
	if bulk && pos+176 < size && answer[0] == 'D' && answer[1] == 0 {
		sock.seq++
		h.stream = sock
		h.last = pos + 176
		h.size = size
		h.crc = crc
		h.op = q[1]
		h.typ = q[2]
		h.file = q[3]
	}
	return answer, nil
}
