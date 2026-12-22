//go:build windows

package device

import (
	"bytes"
	"context"
	"crypto/sha256"
	"encoding/binary"
	"encoding/hex"
	"encoding/json"
	"errors"
	"fmt"
	"hash/crc32"
	"io"
	"os"
	"path/filepath"
	"strings"
	"time"
)

const Target = "INK-BK7258-462000-RBL1"
const MaxOTA = 3400 * 1024

type Bundle struct {
	Target  string
	Version uint32
	File    string
	Bytes   int
	SHA256  string
	Image   string
	Payload []byte `json:"-"`
}

func LoadOTA(path string) (Bundle, error) {
	var b Bundle
	info, e := os.Stat(path)
	if e != nil || !info.Mode().IsRegular() || info.Size() > 8192 {
		return b, errors.New("请选择显示版生成的 ota.json 清单")
	}
	meta, e := os.ReadFile(path)
	if e != nil || json.Unmarshal(meta, &b) != nil || b.File != "app_pack.rbl" || b.Bytes <= 96 || b.Bytes > MaxOTA || b.Target != Target || b.Version>>16 != 4 {
		return b, errors.New("需要 InkCard 4.x 显示版清单和同目录的 app_pack.rbl")
	}
	file := filepath.Join(filepath.Dir(path), b.File)
	info, e = os.Lstat(file)
	if e != nil || !info.Mode().IsRegular() || int64(b.Bytes) != info.Size() {
		return b, errors.New("找不到匹配的 app_pack.rbl")
	}
	b.Payload, e = os.ReadFile(file)
	if e != nil {
		return b, e
	}
	return b, b.Validate()
}

func (b Bundle) Validate() error {
	p := b.Payload
	if b.Target != Target || b.Version>>16 != 4 || b.File != "app_pack.rbl" || b.Bytes != len(p) ||
		len(p) <= 96 || len(p) > MaxOTA || string(p[:6]) != "RBL\x00\x02\x01" || string(p[12:16]) != "app\x00" {
		return errors.New("固件格式、目标或长度不符")
	}
	sum := sha256.Sum256(p)
	if !strings.EqualFold(hex.EncodeToString(sum[:]), b.SHA256) {
		return errors.New("清单 SHA-256 与固件不一致")
	}
	raw := le.Uint32(p[84:])
	if raw <= 1280*1024 || raw > 4160*1024 || int(le.Uint32(p[88:])) != len(p)-96 ||
		le.Uint32(p[92:]) != crc32.ChecksumIEEE(p[:92]) || le.Uint32(p[76:]) != crc32.ChecksumIEEE(p[96:]) {
		return errors.New("RBL 头或内容校验失败")
	}
	return nil
}

type Rehearsal struct {
	Version   uint32
	External  bool
	Bytes     int
	Rebooting bool
	Running   bool
}

var be = binary.BigEndian

func (h *Hub) Update(ctx context.Context, b *Bundle, install bool, progress func(int)) (Rehearsal, error) {
	h.mu.Lock()
	defer h.mu.Unlock()
	var r Rehearsal
	if h.Method != "wifi" || h.key == nil {
		return r, errors.New("请连接设备的局域网管理通道")
	}
	if b != nil {
		if err := b.Validate(); err != nil {
			return r, err
		}
	} else if install {
		return r, errors.New("未选择安装包")
	}
	h.endStream()
	socket, err := h.lanConnect(ctx, false, nil)
	if err != nil {
		return r, err
	}
	defer socket.conn.Close()
	r, err = socket.ota(ctx, b, install, progress)
	if err != nil || !install {
		return r, err
	}
	socket.conn.Close()
	// This network stops on reboot. Don't hammer its former address, which
	// may already route to an unrelated LAN. The caller must verify again.
	if h.direct {
		return r, nil
	}
	// RBL is applied after the final receipt. Verify a fresh handshake and
	// the actual running version; never automatically submit a second time.
	for i := 0; i < 17; i++ {
		if e := pause(ctx, 5*time.Second); e != nil {
			break
		}
		next, e := h.lanConnect(ctx, false, nil)
		if e != nil {
			continue
		}
		state, e := next.ota(ctx, nil, false, nil)
		next.conn.Close()
		if e == nil && state.Version == b.Version {
			state.Running = true
			return state, nil
		}
	}
	return r, errors.New("设备已收包，尚未确认新版本启动。请保持供电，重新连接查询版本，勿重复安装")
}

func (s *lanSession) ota(ctx context.Context, b *Bundle, install bool, progress func(int)) (r Rehearsal, err error) {
	var msg Frame
	var data []byte
	if b != nil {
		data = b.Payload
		msg[1] = 1
		be.PutUint32(msg[8:], b.Version)
	}
	if install {
		msg[1] = 2
	}
	msg[0] = 'U'
	be.PutUint32(msg[4:], uint32(len(data)))
	copy(msg[12:], Target)
	digest := sha256.Sum256(data)
	copy(msg[40:], digest[:])
	nonce := [12]byte{'C'}
	s.conn.SetDeadline(time.Now().Add(20 * time.Second))
	if err = exactWrite(s.conn, s.g.Seal(nil, nonce[:], msg[:], nil)); err != nil {
		return
	}
	receive := func(phase byte) error {
		iv := [12]byte{'R', phase}
		var buf [48]byte
		if _, e := io.ReadFull(s.conn, buf[:]); e != nil {
			return e
		}
		a, e := s.g.Open(nil, iv[:], buf[:], nil)
		if e != nil || len(a) != 32 || !bytes.Equal(a[:4], []byte("IKU1")) || a[4] != phase {
			return errors.New("固件更新应答不匹配")
		}
		if a[5] != 0 {
			why := []string{"", "版本或设备不符", "请检查外部供电和分区", "卡片忙，请回到空气主页", "内存不足", "传输中断", "板端校验未通过", "未收到确认", "OTA 分区回读失败"}
			if int(a[5]) < len(why) {
				return errors.New(why[a[5]])
			}
			return fmt.Errorf("固件拒绝升级（%d）", a[5])
		}
		if a[7] == 0 || be.Uint32(a[16:]) != MaxOTA || int(be.Uint32(a[12:])) != len(data) {
			return errors.New("卡片分区或长度不匹配")
		}
		r.Version = be.Uint32(a[8:])
		r.External = a[6] != 0
		r.Bytes = len(data)
		return nil
	}
	if err = receive(0); err != nil || b == nil {
		return
	}
	if install && (!r.External || b.Version <= r.Version) {
		err = errors.New("安装需接 USB，版本号须高于当前版本")
		return
	}
	for i := 0; i < len(data); i += 4096 {
		if err = ctx.Err(); err != nil {
			return
		}
		iv := [12]byte{'D'}
		be.PutUint32(iv[8:], uint32(i))
		end := min(i+4096, len(data))
		s.conn.SetDeadline(time.Now().Add(20 * time.Second))
		if err = exactWrite(s.conn, s.g.Seal(nil, iv[:], data[i:end], nil)); err != nil {
			return
		}
		if progress != nil {
			progress(end)
		}
	}
	if err = receive(1); err != nil || !install {
		return
	}
	if !r.External || b.Version <= r.Version {
		err = errors.New("提交前供电或版本检查未通过")
		return
	}
	s.conn.SetDeadline(time.Now().Add(240 * time.Second))
	iv := [12]byte{'A'}
	if err = exactWrite(s.conn, s.g.Seal(nil, iv[:], digest[:], nil)); err == nil {
		err = receive(2)
	}
	if err != nil {
		err = errors.New("安装确认后未取得成功回执，请保持供电并查询版本，勿重复安装")
		return
	}
	r.Rebooting = true
	return
}
