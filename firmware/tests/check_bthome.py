"""Decode the firmware's advertising data with Home Assistant's BTHome parser.

Optional hardware-free check. Use Python with bthome-ble==3.25.0 and a C11
compiler (CC defaults to gcc). No scanning or operating-system BLE access.
"""
import math
import os
from pathlib import Path
import subprocess
import tempfile

from bleak.backends.device import BLEDevice
from bthome_ble import BTHomeBluetoothDeviceData
from habluetooth import BluetoothServiceInfoBleak

ROOT = Path(__file__).resolve().parents[1]
ADDRESS = "02:00:00:00:00:01"
UUID = "0000fcd2-0000-1000-8000-00805f9b34fb"

EMIT = r"""
#include <stdio.h>
#include "bthome.h"

int main(void) {
    unsigned now, published, sequence, humidity, pressure, mv, recovering;
    int temp;
    while (scanf("%u%u%u%d%u%u%u%u", &now, &published, &sequence, &temp,
                 &humidity, &pressure, &mv, &recovering) == 8) {
        env_report_t sample = {
            .serial = 1, .published = published, .climate = CLIMATE_OK,
            .env = {true, GAS_VALID, temp, humidity, pressure, 93210},
            .recovering = recovering
        };
        uint8_t ad[31] = {0};
        unsigned count = ink_bthome(ad, &sample, now, mv, sequence);
        if (count > sizeof ad) return 1;
        for (unsigned i = 0; i < count; i++) printf("%02x", ad[i]);
        puts("");
    }
    return ferror(stdin) || ferror(stdout);
}
"""


def packets(rows):
    with tempfile.TemporaryDirectory() as td:
        source = Path(td) / "emit.c"
        app = Path(td) / ("emit.exe" if os.name == "nt" else "emit")
        source.write_text(EMIT, encoding="ascii")
        # Keep MinGW intermediates next to the output. On a redirected Windows
        # temp drive gcc may fail to create its own separate scratch files.
        intermediates = ["-save-temps=obj"] if os.name == "nt" else []
        subprocess.run(
            [os.getenv("CC", "gcc"), *intermediates, "-std=c11", "-Wall", "-Wextra", "-Werror",
             "-I" + str(ROOT / "tests/mock"), "-I" + str(ROOT / "project/ap"),
             str(source), "-o", str(app)], check=True,
        )
        payload = "".join(" ".join(map(str, row)) + "\n" for row in rows)
        lines = subprocess.check_output([str(app)], input=payload, text=True)
    return [bytes.fromhex(line) for line in lines.splitlines()]


def unpack(frame, clock):
    i, fields = 0, {}
    while i < len(frame):
        n = frame[i]
        assert n > 0 and i + n < len(frame)
        key = frame[i + 1]
        assert key not in fields
        fields[key] = frame[i + 2:i + n + 1]
        i += n + 1
    assert i == len(frame) and fields[1] == b"\x06"
    assert fields[0x16][:3] == bytes.fromhex("d2fc40")
    name = fields[8].decode("ascii")
    return BluetoothServiceInfoBleak(
        name, ADDRESS, -50, {}, {UUID: fields[0x16][2:]}, [], "fixture",
        BLEDevice(ADDRESS, name, {}), None, False, clock, None, frame,
    )


def main():
    # First two examples are the accepted extremes. Then run past a packet
    # counter wrap and compare centi-units without using the sender's decoder.
    rows = [(15000, 0, 0, -4000, 0, 30000, 2500, 0),
            (0, 0xFFFFFFFF, 1, 8500, 10000, 110000, 4500, 0)]
    for i in range(2, 260):
        rows.append((12000, 9000, i & 255, (73 * i) % 12501 - 4000,
                     (117 * i) % 10001, 30000 + (1543 * i) % 80001,
                     2500 + (313 * i) % 2001, 0))
    omit = [(9000, 8500, 7, -125, 4950, 101300, mv, 0) for mv in (0, 2499, 4501)]
    silent = [(15001, 0, 1, 2300, 5000, 101300, 3400, 0),
              (3000, 0, 1, 2300, 5000, 101300, 3400, 1)]
    frames = packets(rows + omit + silent)
    assert len(frames) == len(rows) + len(omit) + len(silent)
    assert frames[-2:] == [b"", b""]
    parser = BTHomeBluetoothDeviceData()
    for i, (row, frame) in enumerate(zip(rows + omit, frames[:-2], strict=True)):
        packet = unpack(frame, i * 10.0 + 100.0)
        if i >= len(rows):
            parser = BTHomeBluetoothDeviceData()
        if not i or i >= len(rows):
            assert parser.supported(packet)
        decoded = parser.update(packet)
        metrics = {
            key.key: (item.native_value, decoded.entity_descriptions[key].native_unit_of_measurement)
            for key, item in decoded.entity_values.items()
        }
        _, _, seq, t, rh, pa, mv, _ = row
        expected = {"temperature": (t / 100, "°C"), "humidity": (rh / 100, "%"),
                    "pressure": (pa / 100, "mbar"), "packet_id": (seq, None)}
        if i < len(rows):
            expected["voltage"] = (mv / 1000, "V")
        assert set(metrics) - {"signal_strength"} == set(expected)
        for key, (wanted, unit) in expected.items():
            actual, received = metrics[key]
            assert math.isclose(actual, wanted, abs_tol=1e-6), (i, key, actual, wanted)
            assert received == unit, (key, received, unit)
    print("PASS BTHome BLE: 260 frames incl. ID wrap, 3 battery omissions, 2 silent reports")


if __name__ == "__main__":
    main()
