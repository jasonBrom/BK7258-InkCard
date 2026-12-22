// Package model reads *data* exported by BME AI-Studio. Source files are
// parsed as literal byte lists and never compiled or executed.
package model

import (
	"bytes"
	"encoding/binary"
	"errors"
	"fmt"
	"hash/crc32"
	"inkcard.local/studio/internal/hp"
	"path/filepath"
	"regexp"
	"strconv"
	"strings"
	"unicode/utf8"
)

const DataSize = 2001
const Offset = 136
const Size = Offset + DataSize + 4
const MaxInput = 128 << 10

type Model struct {
	Data    []byte `json:"-"`
	Labels  []string
	SHA256  string
	ID      string
	Example bool
}

var le = binary.LittleEndian
var comments = regexp.MustCompile(`(?s)/\*.*?\*/|//[^\r\n]*`)
var atom = regexp.MustCompile(`^(?:[0-9]{1,3}|0[xX][0-9a-fA-F]{1,2})$`)

func Names(labels []string) error {
	if len(labels) < 2 || len(labels) > 4 {
		return errors.New("卡片支持 2–4 个分类通道")
	}
	seen := map[string]bool{}
	for i, s := range labels {
		if s == "" || strings.TrimSpace(s) != s || !utf8.ValidString(s) || utf8.RuneCountInString(s) > 10 || len(s) > 30 {
			return fmt.Errorf("通道 %d 名称请用 1–10 个字符，去掉首尾空格", i+1)
		}
		for _, r := range s {
			if !(r >= 32 && r <= 126 || r >= 0x4e00 && r <= 0x9fff) {
				return errors.New("卡片名称仅支持常用汉字、英文和半角字符")
			}
		}
		k := strings.ToLower(s)
		if seen[k] {
			return errors.New("类别名称重复")
		}
		seen[k] = true
	}
	return nil
}
func list(text string, source bool) ([]byte, error) {
	if !utf8.ValidString(text) {
		return nil, errors.New("配置文本编码无效")
	}
	t := strings.TrimSpace(comments.ReplaceAllString(strings.TrimPrefix(text, "\ufeff"), ""))
	if source {
		i, j := strings.IndexByte(t, '{'), strings.IndexByte(t, '}')
		if i < 0 || j <= i || strings.Count(t, "{") != 1 || strings.Count(t, "}") != 1 {
			return nil, errors.New("需单个字节数组，只有 extern 声明的头文件请改用 .config 或 .c")
		}
		t = strings.TrimSpace(t[i+1 : j])
	}
	parts := strings.Split(strings.TrimSuffix(t, ","), ",")
	if len(parts) == DataSize+1 && strings.TrimSpace(parts[0]) == "2001" {
		parts = parts[1:]
	}
	if len(parts) != DataSize {
		return nil, errors.New("配置字节数应为 2,001")
	}
	b := make([]byte, DataSize)
	for i, p := range parts {
		x := strings.TrimSpace(p)
		if !atom.MatchString(x) {
			return nil, fmt.Errorf("第 %d 个参数不是字节常量", i+1)
		}
		base := 10
		if strings.HasPrefix(x, "0x") || strings.HasPrefix(x, "0X") {
			base = 16
			x = x[2:]
		}
		n, e := strconv.ParseUint(x, base, 8)
		if e != nil {
			return nil, errors.New("常量超出字节范围")
		}
		b[i] = byte(n)
	}
	return b, nil
}
func Parse(name string, file []byte) (Model, error) {
	if len(file) == 0 || len(file) > MaxInput {
		return Model{}, errors.New("仅支持 128 KiB 以内的单个模型配置")
	}
	if bytes.HasPrefix(file, []byte("ICM3")) {
		return unpack(file)
	}
	ext := strings.ToLower(filepath.Ext(name))
	var e error
	switch ext {
	case ".csv", ".h", ".c":
		file, e = list(string(file), ext != ".csv")
		if e != nil {
			return Model{}, e
		}
	case ".config", ".bin", ".dat":
		if len(file) == DataSize+4 {
			if le.Uint32(file) != DataSize {
				return Model{}, errors.New("配置长度字段错误")
			}
			file = file[4:]
		}
	default:
		return Model{}, errors.New("请先解压并选择 .config、.c、.csv、字节数组头文件或 BOSCH.BIN")
	}
	if len(file) != DataSize {
		return Model{}, errors.New("需要 BSEC 3.3.0.1 的分类配置，共 2,001 个字节")
	}
	if !bytes.Equal(file[:4], []byte{1, 0, 3, 3}) {
		return Model{}, errors.New("配置版本与本卡 BSEC 3.3.0.1 不一致")
	}
	seen := map[byte]bool{}
	for _, v := range file {
		seen[v] = true
	}
	if len(seen) < 5 {
		return Model{}, errors.New("配置缺少有效参数")
	}
	d := hp.Digest(file)
	return Model{Data: bytes.Clone(file), SHA256: d, Example: examples[d]}, nil
}
func (m Model) Package(labels []string) ([]byte, error) {
	if e := Names(labels); e != nil {
		return nil, e
	}
	if len(m.Data) != DataSize || hp.Digest(m.Data) != m.SHA256 {
		return nil, errors.New("模型原始数据已改变")
	}
	if len(m.Labels) > 0 && !same(m.Labels, labels) {
		return nil, errors.New("已有模型包的通道顺序不可修改")
	}
	out := make([]byte, Size)
	copy(out, []byte("ICM3"))
	out[4] = byte(len(labels))
	le.PutUint16(out[6:], DataSize)
	for i, x := range labels {
		copy(out[8+32*i:], []byte(x))
	}
	copy(out[Offset:], m.Data)
	le.PutUint32(out[Size-4:], crc32.ChecksumIEEE(out[:Size-4]))
	return out, nil
}
func same(a, b []string) bool {
	if len(a) != len(b) {
		return false
	}
	for i := range a {
		if a[i] != b[i] {
			return false
		}
	}
	return true
}
func unpack(b []byte) (Model, error) {
	if len(b) != Size || b[4] < 2 || b[4] > 4 || b[5] != 0 || le.Uint16(b[6:]) != DataSize {
		return Model{}, errors.New("ICM3 长度、通道数或保留位不符")
	}
	check := le.Uint32(b[Size-4:])
	if crc32.ChecksumIEEE(b[:Size-4]) != check {
		return Model{}, errors.New("设备模型 CRC32 错误")
	}
	m, e := Parse("data.config", b[Offset:Size-4])
	if e != nil {
		return Model{}, e
	}
	for i := 0; i < int(b[4]); i++ {
		x, _, ok := bytes.Cut(b[8+i*32:40+i*32], []byte{0})
		if !ok {
			return Model{}, errors.New("通道名称缺少终止符")
		}
		m.Labels = append(m.Labels, string(x))
	}
	repack, e := m.Package(m.Labels)
	if e != nil {
		return Model{}, e
	}
	if !bytes.Equal(repack, b) {
		return Model{}, errors.New("名称尾部或保留区异常")
	}
	m.ID = fmt.Sprintf("%08X", check)
	return m, nil
}
