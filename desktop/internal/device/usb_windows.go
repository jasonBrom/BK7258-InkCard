//go:build windows

package device

import (
	"bytes"
	"context"
	"crypto/aes"
	"crypto/cipher"
	"crypto/ecdh"
	"crypto/ecdsa"
	"crypto/hmac"
	"crypto/sha256"
	"crypto/x509"
	"encoding/hex"
	"encoding/pem"
	"errors"
	"fmt"
	"io"
	"os"
	"path/filepath"
	"regexp"
	"strings"
	"sync"
	"time"

	"go.bug.st/serial"
	"go.bug.st/serial/enumerator"
)

// Use the existing InkCard controller identity. No key is generated,
// displayed, included in an export or returned to the frontend.
type USB struct {
	owner    *Hub
	mu       sync.Mutex
	port     io.ReadWriteCloser
	Shared   bool
	identity *ecdh.PrivateKey
	Name     string
}

func pairedPath(file string) (string, error) {
	dir, e := os.UserHomeDir()
	if e != nil {
		return "", errors.New("无法定位已有配对目录")
	}
	return filepath.Join(dir, ".inkcard_music", file), nil
}
func PairedPort() (string, error) {
	name, e := pairedPath("usb")
	if e != nil {
		return "", e
	}
	raw, e := os.ReadFile(name)
	if e != nil || len(raw) > 256 || len(bytes.TrimSpace(raw)) == 0 {
		return "", errors.New("未配置 USB 配对。请先用随板工具绑定这台电脑")
	}
	id := strings.TrimSpace(string(raw))
	ports, e := enumerator.GetDetailedPortsList()
	if e != nil {
		return "", errors.New("无法枚举 USB 设备")
	}
	var match string
	for _, p := range ports {
		if p.IsUSB && strings.EqualFold(p.VID, "1A86") && strings.EqualFold(p.PID, "55D3") && p.SerialNumber == id {
			if match != "" {
				return "", errors.New("发现多台相同标识的设备，请只连接一台")
			}
			match = p.Name
		}
	}
	if match == "" {
		return "", errors.New("没有找到与本机配对的卡片，请检查 USB 数据线")
	}
	return match, nil
}
func controller() (*ecdh.PrivateKey, error) {
	name, e := pairedPath("controller.pem")
	if e != nil {
		return nil, e
	}
	b, e := os.ReadFile(name)
	if e != nil || len(b) > 4096 {
		return nil, errors.New("缺少本机控制器身份，请检查原配对配置")
	}
	defer clear(b)
	block, _ := pem.Decode(b)
	if block == nil || block.Type != "PRIVATE KEY" {
		return nil, errors.New("配对格式不匹配")
	}
	defer clear(block.Bytes)
	k, e := x509.ParsePKCS8PrivateKey(block.Bytes)
	p, ok := k.(*ecdsa.PrivateKey)
	if e != nil || !ok {
		return nil, errors.New("无法读取已有配对")
	}
	me, e := p.ECDH()
	if e != nil || me.Curve() != ecdh.P256() {
		return nil, errors.New("配对类型不匹配")
	}
	return me, nil
}
func Open() (*USB, error) {
	name, e := PairedPort()
	if e != nil {
		return nil, e
	}
	me, e := controller()
	if e != nil {
		return nil, e
	}
	p, e := serial.Open(name, &serial.Mode{BaudRate: 115200, DataBits: 8, StopBits: serial.OneStopBit, Parity: serial.NoParity, InitialStatusBits: &serial.ModemOutputBits{DTR: false, RTS: false}})
	if e != nil {
		if s, err := shared(name); err == nil {
			return &USB{port: s, identity: me, Name: name, Shared: true}, nil
		}
		return nil, fmt.Errorf("%s 无法打开。若有长时记录正在运行，请勿强行占用", name)
	}
	if p.SetReadTimeout(125*time.Millisecond) != nil || p.ResetInputBuffer() != nil {
		p.Close()
		return nil, errors.New("无法初始化卡片串口")
	}
	return &USB{port: p, identity: me, Name: name}, nil
}

// The Lab can use the management window's authenticated USB link. Its
// disconnect only releases the loan; the window owns the driver handle.
func BorrowUSB(h *Hub) *USB { return &USB{owner: h, Name: h.Target} }
func (u *USB) Close() error {
	u.mu.Lock()
	defer u.mu.Unlock()
	if u.owner != nil {
		u.owner = nil
		return nil
	}
	if u.port == nil {
		return nil
	}
	e := u.port.Close()
	u.port = nil
	u.identity = nil
	return e
}

var msg = regexp.MustCompile(`IK([HR])([0-6])=([0-9a-f]+)`)

// USB logs may include unrelated status messages and may be split by the driver.
// Bound the input and retain only correctly sized protocol lines.
func receive(ctx context.Context, r io.Reader, kind byte, n int) ([]byte, error) {
	return receiveWithin(ctx, r, kind, n, 4*time.Second)
}
func receiveWithin(ctx context.Context, r io.Reader, kind byte, n int, timeout time.Duration) ([]byte, error) {
	until := time.Now().Add(timeout)
	var read [512]byte
	var buf []byte
	out := make([]byte, n)
	got := 0
	var seen [7]bool
	for time.Now().Before(until) {
		if e := ctx.Err(); e != nil {
			return nil, e
		}
		m, e := r.Read(read[:])
		if e != nil {
			return nil, errors.New("USB 连接中断")
		}
		buf = append(buf, read[:m]...)
		for {
			pos := bytes.IndexByte(buf, '\n')
			if pos < 0 {
				break
			}
			line := buf[:pos]
			buf = buf[pos+1:]
			for _, a := range msg.FindAllSubmatch(line, -1) {
				i := int(a[2][0] - '0')
				start := 32 * i
				if a[1][0] != kind || start >= n || len(a[3]) != 2*min(n-start, 32) {
					continue
				}
				b, err := hex.DecodeString(string(a[3]))
				if err != nil {
					continue
				}
				if seen[i] {
					if !bytes.Equal(b, out[start:start+len(b)]) {
						return nil, errors.New("串口返回冲突分片")
					}
					continue
				}
				copy(out[start:], b)
				seen[i] = true
				got += len(b)
			}
			if got == n {
				return out, nil
			}
		}
		if len(buf) > 2048 {
			buf = append([]byte(nil), buf[len(buf)-256:]...)
		}
	}
	return nil, incompleteResponse
}
func channel(me *ecdh.PrivateKey, ack []byte) (cipher.AEAD, error) {
	if len(ack) != 69 || string(ack[:4]) != "ICM1" {
		return nil, errors.New("卡片握手格式异常")
	}
	return deriveChannel(me, ack[4:])
}
func deriveChannel(me *ecdh.PrivateKey, point []byte) (cipher.AEAD, error) {
	peer, e := ecdh.P256().NewPublicKey(point)
	if e != nil {
		return nil, errors.New("握手参数无效")
	}
	shared, e := me.ECDH(peer)
	if e != nil {
		return nil, errors.New("握手失败")
	}
	defer clear(shared)
	h := sha256.New()
	h.Write([]byte{2})
	h.Write(shared)
	h.Write(me.PublicKey().Bytes())
	h.Write(point)
	k := h.Sum(nil)
	defer clear(k)
	mac := hmac.New(sha256.New, k)
	mac.Write([]byte("InkCard/Music/1"))
	key := mac.Sum(nil)
	defer clear(key)
	block, e := aes.NewCipher(key)
	if e != nil {
		return nil, e
	}
	return cipher.NewGCM(block)
}
func (u *USB) Exchange(ctx context.Context, plain Frame) (Frame, error) {
	u.mu.Lock()
	defer u.mu.Unlock()
	var result Frame
	if u.owner != nil && plain[0] == 'A' {
		return u.owner.Exchange(ctx, plain)
	}
	if u.port == nil {
		return result, errors.New("USB 未连接")
	}
	if plain[0] != 'A' {
		return result, errors.New("不支持的设备服务")
	}
	send := func(s string) error {
		if e := ctx.Err(); e != nil {
			return e
		}
		m, e := u.port.Write([]byte(s))
		if e != nil || m != len(s) {
			return errors.New("卡片串口写入失败")
		}
		return nil
	}
	if e := send("\r\n"); e != nil {
		return result, e
	}
	if e := pause(ctx, 45*time.Millisecond); e != nil {
		return result, e
	}
	if e := send("ap_cmd inkmu.h\r\n"); e != nil {
		return result, e
	}
	hello, e := receive(ctx, u.port, 'H', 69)
	if e != nil {
		return result, e
	}
	g, e := channel(u.identity, hello)
	if e != nil {
		return result, e
	}
	nonce := [12]byte{'C'}
	payload := g.Seal(nil, nonce[:], plain[:], nil)
	for offset := 0; offset < len(payload); offset += 32 {
		if e = send(fmt.Sprintf("ap_cmd inkmu.%d%x\r\n", offset/32, payload[offset:min(offset+32, len(payload))])); e != nil {
			return result, e
		}
		if e = pause(ctx, 46*time.Millisecond); e != nil {
			return result, e
		}
	}
	r, e := receive(ctx, u.port, 'R', 208)
	if e != nil {
		return result, e
	}
	nonce[0] = 'S'
	v, e := g.Open(nil, nonce[:], r, nil)
	if e != nil || len(v) != 192 {
		return result, errors.New("卡片未通过配对验证，请核对当前固件和控制器")
	}
	copy(result[:], v)
	return result, nil
}
