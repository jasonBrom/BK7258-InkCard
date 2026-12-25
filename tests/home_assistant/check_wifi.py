"""Run the ZIP, firmware HTTP code and a restart on a disposable HA Core.

Use Linux, cc, the SDK mbed TLS tree (SDK_DIR or MBEDTLS_ROOT), and Python
from an HA Core test environment. No device, BLE adapter, or live HA needed.
"""

import asyncio
import os
from pathlib import Path
import socket
import subprocess
import sys
import tempfile
import zipfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]


def local_only(event, args):
    """Keep test HA's network activity on the loopback interface."""
    if event in ("socket.bind", "socket.connect", "socket.sendto"):
        endpoint = args[-1]
        if isinstance(endpoint, tuple) and endpoint[0] not in ("127.0.0.1", "::1"):
            raise PermissionError("Loopback test only")


def compile_client(folder):
    """Compile the same HTTP and GCM implementation linked by the AP."""
    if "MBEDTLS_ROOT" in os.environ:
        tls = Path(os.environ["MBEDTLS_ROOT"])
    elif "SDK_DIR" in os.environ:
        tls = Path(os.environ["SDK_DIR"]) / "ap/components/psa_mbedtls/mbedtls"
    else:
        raise SystemExit("Set SDK_DIR or MBEDTLS_ROOT to use the SDK mbed TLS sources")
    modules = "aes cipher cipher_wrap gcm sha256 platform_util constant_time".split()
    (folder / "ink_tls.h").write_text(
        "#define MBEDTLS_AES_C\n#define MBEDTLS_CIPHER_C\n#define MBEDTLS_GCM_C\n"
        "#define MBEDTLS_SHA256_C\n#define MBEDTLS_CIPHER_MODE_CTR\n",
        encoding="ascii",
    )
    command = [
        "cc", f"-I{tls / 'include'}", f"-I{tls / 'library'}", f"-I{folder}",
        f"-I{ROOT / 'firmware/project/ap'}", '-DMBEDTLS_CONFIG_FILE="ink_tls.h"',
        "-std=gnu11", "-O1", "-g", "-fno-omit-frame-pointer", "-no-pie", "-fno-pie",
        "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
    ]
    client = folder / "client"
    obj = folder / "test.o"
    subprocess.run(command + ["-Wall", "-Wextra", "-Werror", "-c",
                   HERE / "wifi_client.c", "-o", obj], check=True)
    sources = [tls / "library" / f"{name}.c" for name in modules]
    subprocess.run(command + [obj, *sources, "-o", client], check=True)
    return client


async def install(folder, mode):
    """Test HA's HTTP server and persistent config entries without mocks."""
    import aiohttp
    from homeassistant import auth, bootstrap, config_entries, loader, setup
    from homeassistant.const import STATE_UNAVAILABLE
    from homeassistant.core import HomeAssistant
    from homeassistant.data_entry_flow import FlowResultType
    from homeassistant.helpers import entity_registry as er
    from test_protocol import pages

    sys.path.insert(0, str(folder))
    hass = HomeAssistant(str(folder))
    hass.config.skip_pip = True
    loader.async_setup(hass)
    hass.config_entries = config_entries.ConfigEntries(hass, {})
    try:
        assert await bootstrap.async_load_base_functionality(hass)
        hass.auth = await auth.auth_manager_from_config(hass, [], [])
        await hass.config_entries.async_initialize()
        if mode == "first":
            with socket.socket() as sock:
                sock.bind(("127.0.0.1", 0))
                port = sock.getsockname()[1]
            (folder / "port").write_text(str(port))
        else:
            port = int((folder / "port").read_text())
        config = {"http": {"server_host": ["127.0.0.1"], "server_port": port}}
        for domain in ("http", "webhook", "inkcard"):
            if not await setup.async_setup_component(hass, domain, config):
                raise RuntimeError(f"Setup failed for {domain}")
        await hass.async_start()
        await hass.async_block_till_done()
        async with aiohttp.ClientSession() as session:
            url = f"http://127.0.0.1:{port}/api/webhook/inkcard_not_paired"
            async with session.get(url) as resp:
                assert resp.status == 200 and not await resp.read()
        if mode == "first":
            flow = hass.config_entries.flow
            first = await flow.async_init("inkcard", context={"source": "user"})
            assert first["type"] == FlowResultType.FORM
            panel = await flow.async_configure(first["flow_id"], {"address": "wifi"})
            assert panel["step_id"] == "wifi"
            done = await flow.async_configure(first["flow_id"], {})
            assert done["type"] == FlowResultType.CREATE_ENTRY
        await hass.async_block_till_done()
        (entry,) = hass.config_entries.async_entries("inkcard")
        assert entry.state == config_entries.ConfigEntryState.LOADED, entry.state
        assert Path(sys.modules["custom_components.inkcard"].__file__).is_relative_to(folder)
        sensors = er.async_entries_for_config_entry(er.async_get(hass), entry.entry_id)
        ids = sorted(s.entity_id for s in sensors)
        assert len(ids) == 12
        store = folder / "ids"
        if mode == "first":
            store.write_text("\n".join(ids))
        else:
            assert store.read_text() == "\n".join(ids)
        assert all(hass.states.get(s).state == STATE_UNAVAILABLE for s in ids)
        payload = (170).to_bytes(4, "little") + b"".join(pages())
        child = await asyncio.create_subprocess_exec(
            os.environ["INKCARD_HA_CLIENT"], str(port), stdin=asyncio.subprocess.PIPE
        )
        async with asyncio.timeout(10):
            await child.communicate(bytes.fromhex(entry.data["key"]) + payload)
        assert child.returncode == 0, child.returncode
        await hass.async_block_till_done()
        assert all(hass.states.get(s).state != STATE_UNAVAILABLE for s in ids)
        print("PASS", mode, "| packaged HA + stock HTTP webhook + C sender | 12 entities")
    finally:
        await hass.async_stop(force=True)


def check():
    """Build from the current tree, then run fresh Python processes on one config."""
    python = [sys.executable, "-Bu"]
    with tempfile.TemporaryDirectory(prefix="ink-wifi-") as tmp:
        base = Path(tmp).resolve()
        folder = base / "config"
        archive = base / "InkCard-Home-Assistant.zip"
        client = compile_client(base)
        env = dict(os.environ, INKCARD_HA_CLIENT=str(client), INKCARD_HA_ZIP=str(archive))
        subprocess.run([*python, ROOT / "tools/package_home.py", archive], check=True)
        subprocess.run([*python, HERE / "test_runtime.py"], env=env, check=True, timeout=95)
        with zipfile.ZipFile(archive) as packaged:
            assert all(n.startswith("custom_components/inkcard/") and ".." not in n
                       for n in packaged.namelist())
            packaged.extractall(folder)
        for mode in ("first", "restart"):
            subprocess.run([*python, __file__, folder, mode], env=env, check=True, timeout=95)


if __name__ == "__main__":
    if len(sys.argv) == 1:
        check()
    elif len(sys.argv) == 3 and sys.argv[2] in ("first", "restart"):
        sys.addaudithook(local_only)
        asyncio.run(asyncio.wait_for(install(Path(sys.argv[1]), sys.argv[2]), 60))
    else:
        raise SystemExit("Run without arguments")
