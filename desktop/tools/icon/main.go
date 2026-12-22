// Build the Windows resource and window icon from the application's own
// mountain mark. This utility does not load artwork or fonts.
package main

import (
	"bytes"
	"encoding/binary"
	"image"
	"image/color"
	"image/png"
	"os"
)

func must(e error) {
	if e != nil {
		panic(e)
	}
}

// Same 56-unit silhouette as web/public/mark.svg. Sample the vector
// outline separately for each Windows size to keep small icons crisp.
func pixel(x, y float64) color.NRGBA {
	x *= 1.4
	y *= 1.4
	if x+y > 100 {
		return color.NRGBA{}
	}
	left := y >= 7 && y <= 39 && x >= 5+(39-y)*.5 && x <= 21+(y-7)*.5 && x <= 22+(39-y)*.5
	right := y >= 15 && y <= 39 && x >= 38-(y-15)*.5 && x <= 38+(y-15)*.5
	d := (y - 43) * .5
	base := y >= 43 && y <= 47 && (x >= 5 && x <= 41-d || x >= 44-d && x <= 49-d)
	if left || right || base {
		return color.NRGBA{23, 25, 29, 255}
	}
	return color.NRGBA{255, 241, 0, 255}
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
			must(os.WriteFile("lab/logo.png", p, 0644))
		}
	}
	must(os.WriteFile("tools/icon/InkCard.ico", header, 0644))
}
