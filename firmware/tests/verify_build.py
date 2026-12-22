"""Check a newly built AP/CP factory image against its inputs and flash layout."""
import hashlib
import json
from pathlib import Path
import re
import subprocess
import sys

build, variant, source, stage = sys.argv[1:]
build, source, stage = map(Path, (build, source, stage))
files = {p.relative_to(source) for p in source.rglob("*") if p.is_file()}
for n in files - {Path("ap/build_variant.h")}:
    if (stage/n).read_bytes() != (source/n).read_bytes():
        raise ValueError(f"staged source differs: {n}")
enable = int(variant == "display")
assert f"#define BADGE_EPD_ENABLE {enable}\n" in (stage/"ap/build_variant.h").read_text()
image = (build/"package/all-app.bin").read_bytes()
sections = {s["Name"]: s for s in json.loads((build/"partitions/partitions.json").read_text())["section"]}
assert max(s["Offset"]+s["Size"] for s in sections.values()) == 8*1024*1024
assert sections["primary_bootloader"]["Offset"] == 0 and any(image[:32])
assert len(image) <= sections["ota"]["Offset"]
digest = lambda data: hashlib.sha256(data).hexdigest()
report = {"variant": variant, "image_bytes": len(image), "sha256": digest(image), "cores": {}}
tree = hashlib.sha256()
for n in sorted(files):
    tree.update(n.as_posix().encode()+b"\0"+hashlib.sha256((source/n).read_bytes()).digest())
report["project_sha256"] = tree.hexdigest()
for core, name in [("cp","bk7258"),("ap","bk7258_ap")]:
    raw = (build/name/"app.bin").read_bytes()
    part = sections[f"primary_{core}_app"]
    start, capacity = part["Offset"], part["Size"]
    used = ((len(raw)+31)//32)*34
    assert used <= capacity and start+used <= len(image)
    for pos in range(0,len(raw),32):
        block = raw[pos:pos+32]
        where = start + (pos//32)*34
        if image[where:where+len(block)] != block:
            raise ValueError(f"{core} packaging mismatch at {where:#x}")
    cfg = (build/name/"config/sdkconfig.h").read_text()
    assert "#define CONFIG_GPIO_DYNAMIC_WAKEUP_SOURCE_MAX_CNT 8" in cfg
    assert "#define CONFIG_LOG_LEVEL 3\n" in cfg
    assert not re.search(r"^#define CONFIG_(AT|ENABLE_WIFI_DEFAULT_CONNECT|BLUETOOTH_AUTO_ENABLE) 1$",cfg,re.M)
    if core == "ap":
        for k in ["PSRAM", "BLE", "BLUETOOTH_AP", "EASY_FLASH", "AUDIO_ADC", "AUDIO_DAC", "AUDIO_RING_BUFF", "TRNG_SUPPORT", "PSA_MBEDTLS", "SDCARD", "PWM", "GPIO_DEFAULT_SET_SUPPORT", "USR_GPIO_CFG_EN", "PIN_SDIO_GROUP_1", "SYS_PRINT_DEV_MAILBOX"]:
            assert f"#define CONFIG_{k} 1\n" in cfg, k
        for k in ["SDIO_4LINES_EN","SDCARD_BUSWIDTH_4LINE"]:
            assert f"#define CONFIG_{k} 1\n" not in cfg
        assert "#define CONFIG_SDCARD_DEFAULT_CLOCK_FREQ 1\n" in cfg
        elf = build/name/"app.elf"
        symbols = subprocess.check_output(["arm-none-eabi-nm",str(elf)],text=True)
        for fn in ("monitor_start","air_plan","air_process","hp_accept","inference_step","bsec_do_steps","bsec_sensor_control","hp_sensor_read","nose_export", "main", "sensors_sample","board_beep","wait_for_event","app_input","ui_render","book_open","app_open_page","net_beacon","nose_start","voice_init","voice_toggle","music_init","music_view","mp3dec_decode_frame","voice_local","local_words","Wanson_ASR_Recog","net_pair","net_init","net_confirm","photo_load","nfc_uid","imu_read"):
            if not enable and fn in ('music_init','mp3dec_decode_frame'):continue
            assert re.search(r" T "+fn+"$",symbols,re.M), fn
        assert not re.search(r" T trail_(tick|begin)$",symbols,re.M)
        assert bool(re.search(r" T epd_present$",symbols,re.M)) == bool(enable)
    else:
        assert "#define CONFIG_UART_PRINT_PORT 0\n" in cfg
    report["cores"][core]={"offset": hex(start), "logical_bytes": len(raw), "encoded_bytes": used,
                           "partition_bytes": capacity, "raw_sha256": digest(raw)}
print(json.dumps(report,indent=2))
