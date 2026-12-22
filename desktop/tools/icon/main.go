// Build the Windows resource and window icon from the application's own
// mountain mark. This utility does not load artwork or fonts.
package main

import (
	"bytes"
	"encoding/binary"
	"image"
	"image/color"
	"image/png"
	"math"
	"os"
)

func must(e error) {
	if e != nil {
		panic(e)
	}
}
func square(x float64) float64 { return x * x }
func pixel(x, y float64) color.NRGBA {
	x *= 1.4
	y *= 1.4
	if square(max(0, math.Abs(x-28)-20))+square(max(0, math.Abs(y-28)-20)) > 64 {
		return color.NRGBA{}
	}
	if (y >= 44 && y <= 47 && x >= 5 && x <= 51) ||
		(y >= 18 && y <= 40 && x >= 39-(y-18)*.5 && x <= 39+(y-18)*12/22) ||
		(y >= 6 && y <= 40 && x >= 22-(y-6)*.5 && x <= 22+(y-6)*.5 && x <= 25+(40-y)*.5) {
		return color.NRGBA{23, 25, 21, 255}
	}
	return color.NRGBA{211, 251, 64, 255}
}
func draw(n int) []byte {
	b := image.NewNRGBA(image.Rect(0, 0, n, n))
	for y := 0; y < n; y++ {
		for x := 0; x < n; x++ {
			var r, g, h, a int
			for j := 0; j < 8; j++ {
				for i := 0; i < 8; i++ {
					v := pixel(40*(float64(x*8+i)+.5)/float64(n*8), 40*(float64(y*8+j)+.5)/float64(n*8))
					if v.A > 0 {
						r += int(v.R)
						g += int(v.G)
						h += int(v.B)
						a++
					}
				}
			}
			if a > 0 {
				b.SetNRGBA(x, y, color.NRGBA{byte(r / a), byte(g / a), byte(h / a), byte((a*255 + 32) / 64)})
			}
		}
	}
	var w bytes.Buffer
	must(png.Encode(&w, b))
	return w.Bytes()
}
func main() {
	sizes := []int{16, 20, 24, 32, 40, 48, 64, 128, 256}
	header := make([]byte, 6+len(sizes)*16)
	header[2] = 1
	header[4] = byte(len(sizes))
	idx := len(header)
	for j, s := range sizes {
		p := draw(s)
		it := header[6+j*16:]
		it[0] = byte(s)
		it[1] = byte(s)
		it[4] = 1
		it[6] = 32
		binary.LittleEndian.PutUint32(it[8:], uint32(len(p)))
		binary.LittleEndian.PutUint32(it[12:], uint32(idx))
		header = append(header, p...)
		idx += len(p)
		if s == 256 {
			must(os.WriteFile("../web/public/logo.png", p, 0644))
		}
	}
	must(os.WriteFile("tools/icon/InkCard.ico", header, 0644))
}
