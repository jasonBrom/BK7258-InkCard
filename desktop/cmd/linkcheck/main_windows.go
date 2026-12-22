//go:build windows

// Read-only diagnostic for a previously paired card. Run next to InkBle.exe.
package main

import (
	"context"
	"encoding/binary"
	"encoding/json"
	"errors"
	"flag"
	"fmt"
	"inkcard.local/studio/internal/device"
	"os"
	"time"
)

func check() error {
	mode := flag.String("via", "serial", "serial, bluetooth, wifi")
	target := flag.String("target", "", "COM port or local IPv4 address")
	slot := flag.Int("slot", 4, "0..3 stored slot or 4 for an existing legacy controller")
	flag.Parse()
	ctx, stop := context.WithTimeout(context.Background(), 100*time.Second)
	defer stop()
	if *mode == "serial" && *target == "" {
		p, e := device.PairedPort()
		if e != nil {
			return e
		}
		*target = p
	}
	hub, e := device.OpenHub(ctx, *mode, *target, *slot, false, nil)
	if e != nil {
		return e
	}
	defer hub.Close()
	var version, seq, tf uint32
	for _, op := range []byte{0, 3, 0} {
		a, err := hub.Exchange(ctx, device.Frame{'D', op})
		if err != nil {
			return err
		}
		if a[0] != 'D' || a[1] != 0 || a[2] != op || a[3] != 1 {
			return fmt.Errorf("D%d refused %d", op, a[1])
		}
		if op == 0 {
			version = binary.LittleEndian.Uint32(a[4:8])
			seq = binary.LittleEndian.Uint32(a[8:12])
			if version>>16 != 4 || seq == 0 || binary.LittleEndian.Uint32(a[12:16]) >= 20000 {
				return errors.New("no live 4.x climate sample")
			}
		} else {
			tf = binary.LittleEndian.Uint32(a[60:64])
		}
	}
	return json.NewEncoder(os.Stdout).Encode(map[string]any{"via": *mode, "firmware": version, "seq": seq, "logBytes": tf})
}
func main() {
	if e := check(); e != nil {
		fmt.Fprintln(os.Stderr, e)
		os.Exit(1)
	}
}
