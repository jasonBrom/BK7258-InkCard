//go:build windows

package device

import (
	"context"
	"crypto/cipher"
	"errors"
	"fmt"
	"io"
	"time"
)

const WindowSize = 256 * 1024

// FileWindow joins an existing D4 transfer. The caller cannot select
// a path, pair a controller, or send an OTA command through this API.
func (h *Hub) FileWindow(ctx context.Context, header Frame, data []byte, progress func(int)) error {
	h.mu.Lock()
	defer h.mu.Unlock()
	if h.key == nil {
		return errors.New("管理连接已断开")
	}
	if err := validWindow(header, len(data)); err != nil {
		return err
	}
	h.endStream()
	switch h.Method {
	case "bluetooth":
		if h.ble == nil {
			return errors.New("蓝牙已断开")
		}
		hello := h.hello(false)
		ack, e := h.ble.packet(ctx, hello, true, 12*time.Second)
		if e != nil {
			return e
		}
		g, e := h.derive(hello, ack, nil)
		if e != nil {
			return e
		}
		return streamFile(ctx, g, header, data, h.ble.otaPacket, progress)
	case "wifi":
		s, e := h.lanConnect(ctx, false, nil)
		if e != nil {
			return e
		}
		defer s.conn.Close()
		return streamFile(ctx, s.g, header, data, func(ctx context.Context, seq int, wire []byte) ([]byte, error) {
			s.conn.SetDeadline(time.Now().Add(35 * time.Second))
			if e := exactWrite(s.conn, wire); e != nil {
				return nil, e
			}
			if seq >= 0 && (seq+1)*4096 < len(data) {
				return nil, nil
			}
			buf := make([]byte, 48)
			_, e := io.ReadFull(s.conn, buf)
			return buf, e
		}, nil)
	}
	return errors.New("当前连接不支持无线快传")
}
func validWindow(q Frame, n int) error {
	t, slot := q[2], q[3]
	size, at := le.Uint32(q[8:]), le.Uint32(q[4:])
	target := t == 1 && slot < 100 || (t == 2 || t == 3) && slot == 0 || t >= 10 && t <= 19 && slot < 8
	if q[0] != 'B' || q[1] != 5 || !target || n <= 0 || n > WindowSize || uint32(n) != le.Uint32(q[16:]) || size > 512<<20 || at >= size || uint32(n) > size-at {
		return errors.New("文件分块范围或类型不正确")
	}
	return nil
}

type fileSend func(context.Context, int, []byte) ([]byte, error)

func streamFile(ctx context.Context, g cipher.AEAD, header Frame, data []byte, send fileSend, progress func(int)) error {
	base := le.Uint32(header[4:])
	receipt := func(wire []byte, stage byte, pos uint32) error {
		iv := [12]byte{'F', stage}
		msg, e := g.Open(nil, iv[:], wire, nil)
		if e != nil || len(msg) != 32 || string(msg[:4]) != "ICF1" || msg[4] != stage {
			return errors.New("文件传输回执校验失败")
		}
		if msg[5] != 0 {
			return fmt.Errorf("卡片拒绝文件分块（%d）", msg[5])
		}
		if be.Uint32(msg[8:]) != pos {
			return errors.New("文件偏移与卡片不一致")
		}
		return nil
	}
	if err := ctx.Err(); err != nil {
		return err
	}
	nonce := [12]byte{'C'}
	res, err := send(ctx, -1, g.Seal(nil, nonce[:], header[:], nil))
	if err != nil {
		return err
	}
	if err = receipt(res, 0, base); err != nil {
		return err
	}
	for i := 0; i < len(data); i += 4096 {
		if err = ctx.Err(); err != nil {
			return err
		}
		end := min(i+4096, len(data))
		iv := [12]byte{'B'}
		be.PutUint32(iv[8:], base+uint32(i))
		res, err = send(ctx, i/4096, g.Seal(nil, iv[:], data[i:end], nil))
		if err != nil {
			return err
		}
		if end == len(data) || len(res) > 0 {
			if err = receipt(res, 1, base+uint32(len(data))); err != nil {
				return err
			}
			if end != len(data) {
				return errors.New("文件传输提前结束")
			}
		} else if progress != nil {
			progress(int(base) + end)
		}
	}
	return nil
}
