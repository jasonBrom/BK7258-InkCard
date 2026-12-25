"""Compile and run the firmware logic and peripheral fault-injection tests."""
import argparse
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import csv

parser = argparse.ArgumentParser()
parser.add_argument("--sanitize", action="store_true")
args = parser.parse_args()
tests = Path(__file__).resolve().parent
ap = tests.parent / "project" / "ap"
common = [os.environ.get("CC","gcc"), "-std=c11", "-Wall", "-Wextra", "-Werror",
          "-I"+str(tests/"mock"), "-I"+str(ap)]
if args.sanitize:
    common += ["-fsanitize=address,undefined", "-fno-omit-frame-pointer","-no-pie"]
os.chdir(tests.parent)
if os.environ.get("INK_FRAMES"):
    # The native font test emits a sample before the UI tests start.
    Path(os.environ["INK_FRAMES"]).mkdir(parents=True,exist_ok=True)
cases = {"phase":["display.c"],"phone":[],"preferences":[],"ahead":["controller.c","book.c","elevation.c","tag.c"],"stems":["controller.c","book.c","elevation.c","tag.c"],"cache":["controller.c","book.c","elevation.c","tag.c"],"stable":[],"reference":[],"climate":[],"elevation":["elevation.c"], "tag":["tag.c"],"odor": [], "speech": [], "meter": [], "air": ["ui.c","controller.c","book.c","elevation.c","tag.c"], "media": ["media.c"], "ui": ["ui.c","controller.c","book.c","elevation.c","tag.c"], "core": [], "storage": ["storage.c"], "ink":["ui.c","controller.c","book.c","elevation.c","tag.c","display.c"],"display": ["display.c"], "sleep": ["input_power.c"]}
cases["home_ad"]=["elevation.c"]
cases["station"]=[]
cases["panel_store"]=[]
cases["energy"]=[]
cases["lab_ble"]=[]
cases["photo"]=[]
cases["scan_heat"]=[]
cases["control"]=["controller.c","book.c","elevation.c","tag.c"]
cases["air_readout"]=["elevation.c"]
cases["epd_care"]=["display.c"]
cases["epd_bus"]=["display.c"]
cases["epd_power"]=[]
cases["gray_panel"]=[]
cases["paper"]=[]
cases["gray_pixels"]=[]
cases["tf_power"]=[]
cases["tf_wake"]=[]
cases["tf_meter"]=[]
cases["trend"]=[]
cases["dots"]=[]
cases["ridge"]=[]
subprocess.run([sys.executable, "-B", tests/"test_tf_meter_tool.py"], check=True)
subprocess.run([sys.executable, "-B", tests/"test_tf_check_tool.py"], check=True)
with tempfile.TemporaryDirectory() as temp:
    sub=Path(temp)/"regions"
    subprocess.run(common+["-DBOOK_HOST_TEST","-DBADGE_EPD_ENABLE=1","-ffunction-sections","-fdata-sections",
               "-Wl,--gc-sections","-O2",tests/"test_regions.c","-o",sub],check=True)
    subprocess.run([sub],check=True)
    slot=Path(temp)/"model-slot"
    subprocess.run(common+[tests/"test_model_slot.c",ap/"air_usb.c",ap/"model_slot.c",
                           ap/"hp354.c",ap/"badge_core.c","-lm","-o",slot],check=True)
    subprocess.run([slot],check=True)
    spec=Path(temp)/"spectrum"
    subprocess.run(common+[tests/"test_spectrum.c","-lm","-o",spec],check=True)
    subprocess.run([spec],check=True)
    for name, files in cases.items():
        if "book.c" in files:files=files+["../../tests/mock/books.c"]
        exe = Path(temp)/(name + (".exe" if os.name == "nt" else ""))
        flags = ["-DBOOK_HOST_TEST"]
        if name in ("epd_power","gray_panel","gray_pixels","paper"):flags.append("-O2")
        if name=="ui":flags.append("-DINK_LAYOUT_TEST")
        if name in ("air", "display", "ink", "phase", "epd_care", "epd_bus", "epd_power", "gray_panel", "paper"):
            flags.append("-DBADGE_EPD_ENABLE=1")
        subprocess.run(common + flags + [tests/f"test_{name}.c", ap/"terminal.c", ap/"badge_core.c"]
                       + [ap/f for f in files] + ["-lm","-o", exe], check=True)
        if name!="ui":
            subprocess.run([exe], check=True)
            if name=="phone":
                fixture=subprocess.check_output([exe,"--wire"],text=True)
                assert fixture==(tests/"phone-wire.txt").read_text(encoding="ascii")
                print("PASS 8 paired BLE fixtures from firmware to companion",flush=True)
            continue
        # Exercise the same frames without PSRAM glyph caching.
        a=Path(os.environ.get("INK_FRAMES") or Path(temp)/'cached')
        b=Path(temp)/'nocache'
        for dst in (a,b):dst.mkdir(exist_ok=True,parents=True)
        subprocess.run([exe],check=True,env=dict(os.environ,INK_FRAMES=str(a)))
        subprocess.run(common+flags+["-DINK_NO_CACHE",tests/'test_ui.c',ap/'terminal.c',ap/'badge_core.c']
                       +[ap/f for f in files]+["-lm","-o",exe],check=True)
        subprocess.run([exe],check=True,env=dict(os.environ,INK_FRAMES=str(b)))
        frames=list(b.glob("*.raw"))+list(b.glob("*.g4"))
        assert len(frames)>=100
        for frame in frames:
            assert (a/frame.name).read_bytes()==frame.read_bytes(),frame.name
        print("PASS",len(frames),"cached and fallback frames are bit-identical",flush=True)

    # Use only the just-rendered fixtures, even if INK_FRAMES points
    # to a directory that also contains older public screenshots.
    for name in ("epd_bus", "paper"):
        subprocess.run([Path(temp)/(name + (".exe" if os.name == "nt" else "")),
                        "--rendered"], cwd=b, check=True)

    for name in ("book","nose"):
        exe=Path(temp)/name
        subprocess.run(common+["-DBOOK_HOST_TEST",tests/(name+"_test.c"),ap/(name+".c"),ap/"badge_core.c",*([tests/"mock/books.c"] if name=="book" else []),"-o",exe],check=True)
        subprocess.run([exe],check=True)

    # Optional private trace for board regression. No field data in Git.
    if os.environ.get("INK_SENSOR_TRACE"):
        with Path(os.environ["INK_SENSOR_TRACE"]).open(encoding="utf-8-sig") as src:
            rows=list(csv.DictReader(src))
        assert len(rows)==248
        keys="seq status gas_msb gas_lsb driver_ohm temp_x100 rh_x100 pressure_Pa".split()
        stream="".join(" ".join(r[k] for k in keys)+"\n" for r in rows)
    else:
        from sensor_cases import trace
        stream=trace()
    exe=Path(temp)/'gas'
    subprocess.run(common+[tests/'test_gas.c',ap/'terminal.c',ap/'badge_core.c','-o',exe],check=True)
    subprocess.run([exe],input=stream,text=True,check=True)

    devices=Path(temp)/'devices'
    subprocess.run(common+["-ffunction-sections","-Wl,--gc-sections","-I"+str(ap/"vendor"),
                            tests/'test_devices.c',"-o",devices],check=True)
    subprocess.run([devices],check=True)

    exe=Path(temp)/'sensor'
    subprocess.run(common+["-ffunction-sections","-Wl,--gc-sections","-I"+str(ap/"vendor"),
                            tests/'test_sensor.c',ap/'terminal.c',ap/'badge_core.c',ap/'vendor/bme69x.c',
                            "-o",exe],check=True)
    subprocess.run([exe],input=stream,text=True,check=True)
