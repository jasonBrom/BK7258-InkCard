"""Exercise BLE, Wi-Fi and a disposable registry in Home Assistant Core.

Run this file with Python from a Home Assistant environment. No Bluetooth
hardware, HA account or production configuration is required. The Wi-Fi test
binds only to loopback. Set INKCARD_HA_ZIP to test the packaged integration.
"""

from __future__ import annotations

import asyncio
import os
from pathlib import Path
import shutil
import sys
import tempfile
from time import monotonic
from types import SimpleNamespace
from unittest.mock import patch

from homeassistant import bootstrap, config_entries, loader
from homeassistant.components import bluetooth, webhook
from homeassistant.const import STATE_UNAVAILABLE
from homeassistant.core import HomeAssistant
from homeassistant.data_entry_flow import FlowResultType
from homeassistant.helpers import entity_registry as er

from test_protocol import COMPONENT, pages, wire

ADDRESS = "D0:12:34:56:78:90"
OTHER = "C0:00:01:02:03:04"
DOMAIN = "inkcard"


async def exercise(hass: HomeAssistant) -> None:
    """Replace only the Bluetooth source. Use HA flows, platforms and registries."""
    hass.config.skip_pip = True
    loader.async_setup(hass)
    hass.config_entries = config_entries.ConfigEntries(hass, {})
    assert await bootstrap.async_load_base_functionality(hass)
    for component in ("bluetooth_adapters", "bluetooth", "webhook"):
        hass.config.components.add(component)
    assert DOMAIN in await loader.async_get_custom_components(hass)
    start = monotonic()
    listeners = {}

    def report(page, address=ADDRESS, delta=0):
        return SimpleNamespace(
            address=address,
            time=start + delta,
            service_data={wire.SERVICE_UUID: page},
            connectable=False,
        )

    def subscribe(instance, callback, matcher, mode):
        assert instance is hass and matcher["connectable"] is False
        assert mode == bluetooth.BluetoothScanningMode.PASSIVE
        address = matcher["address"]
        listeners[address] = callback
        callback(report(pages()[0], address), bluetooth.BluetoothChange.ADVERTISEMENT)
        return lambda: listeners.pop(address)

    def found(instance, *, connectable):
        assert instance is hass and connectable is False
        return [report(pages()[1]), report(pages()[0], OTHER), report(b"bad", "A"),
                report(pages()[0], "B", -200)]

    with (
        patch.object(bluetooth, "async_register_callback", subscribe),
        patch.object(bluetooth, "async_discovered_service_info", found),
    ):
        flow = hass.config_entries.flow
        result = await flow.async_init(
            DOMAIN, context={"source": "bluetooth"}, data=report(pages()[0])
        )
        assert result["type"] == FlowResultType.FORM, result
        assert result["step_id"] == "bluetooth_confirm"
        result = await flow.async_configure(result["flow_id"], {})
        assert result["type"] == FlowResultType.CREATE_ENTRY, result
        entry = result["result"]
        await hass.async_block_till_done()
        assert entry.state == config_entries.ConfigEntryState.LOADED, entry.state
        assert len(listeners) == 1 and ADDRESS in listeners
        registry = er.async_get(hass)
        entries = er.async_entries_for_config_entry(registry, entry.entry_id)
        assert len(entries) == 12 and len({e.device_id for e in entries}) == 1
        assert entries[0].device_id is not None

        def state(key, address=ADDRESS):
            domain = "binary_sensor" if key in ("charging", "usb") else "sensor"
            entity_id = registry.async_get_entity_id(domain, DOMAIN, f"{address}_{key}")
            return hass.states.get(entity_id).state

        def send(page, address=ADDRESS, delta=0):
            listeners[ADDRESS](report(page, address, delta), bluetooth.BluetoothChange.ADVERTISEMENT)

        assert state("temperature") == "-1.25" and state("iaq") == STATE_UNAVAILABLE
        send(pages()[1], OTHER)
        send(b"invalid")
        send(pages()[1], delta=-200)
        assert state("iaq") == STATE_UNAVAILABLE
        send(pages()[1], delta=-12)
        send(pages()[2], delta=-5)
        assert state("iaq") == "82.4" and state("humidity") == "49.5"
        assert state("pressure") == "1013.25" and state("resistance") == "93.21"
        assert state("usb") == state("charging") == "on" and state("eco2") == "983"
        assert state("tvoc") == "322" and float(state("altitude")) == 0
        assert state("accuracy") == "3" and state("voltage") == "3.9"
        with patch("custom_components.inkcard.coordinator.monotonic", return_value=start + 80):
            entry.runtime_data._publish()
            assert state("iaq") == STATE_UNAVAILABLE and state("humidity") == "49.5"
            assert state("resistance") == "93.21"
            p = bytearray(pages()[1])
            p[1] = 10
            send(bytes(p), delta=79)
            assert state("iaq") == "82.4"
            cooling = bytearray(pages()[0])
            cooling[1] = 11
            cooling[9] |= 4
            send(bytes(cooling), delta=80)
            assert state("iaq") == state("resistance") == STATE_UNAVAILABLE
            assert state("temperature") == "-1.25"
        repeat = await flow.async_init(
            DOMAIN, context={"source": "bluetooth"}, data=report(pages()[1])
        )
        assert repeat["type"] == FlowResultType.ABORT and repeat["reason"] == "already_configured"
        choose = await flow.async_init(DOMAIN, context={"source": "user"})
        assert choose["type"] == FlowResultType.FORM
        manual = await flow.async_configure(choose["flow_id"], {"address": OTHER})
        await hass.async_block_till_done()
        assert manual["result"].state == config_entries.ConfigEntryState.LOADED
        assert len(listeners) == 2
        assert len(hass.states.async_all()) == 24
        # Optional explicit local capture from the paired card's USB preview.
        # Only the second test entry receives it. Never log personal readings.
        if file := os.environ.get("INKCARD_USB_PREVIEW"):
            sys.path.insert(0, str(COMPONENT.parents[1] / "firmware" / "tools"))
            from ink_home import decode
            values, data = decode(Path(file).read_bytes(), wire)
            for raw in data:
                listeners[OTHER](report(raw, OTHER, monotonic()-start), bluetooth.BluetoothChange.ADVERTISEMENT)
            await hass.async_block_till_done()
            for key, value in values.items():
                current = state(key, OTHER)
                if value is None:
                    assert current == STATE_UNAVAILABLE, key
                elif isinstance(value, bool):
                    assert current == ("on" if value else "off"), key
                else:
                    assert abs(float(current) - value) < .0001, key
            print("USB preview PASS", len(values), "entity mappings", sum(v is not None for v in values.values()), "available")

        # No local Bluetooth adapter or enabled Bluetooth integration required.
        hass.config.components.remove("bluetooth")
        empty = await flow.async_init(DOMAIN, context={"source": "user"})
        assert empty["type"] == FlowResultType.FORM
        setup = await flow.async_configure(empty["flow_id"], {"address": "wifi"})
        assert setup["type"] == FlowResultType.FORM and setup["step_id"] == "wifi"
        code = setup["description_placeholders"]["code"]
        assert len(code) == 64
        created = await flow.async_configure(setup["flow_id"], {})
        assert created["type"] == FlowResultType.CREATE_ENTRY
        wifi = created["result"]
        await hass.async_block_till_done()
        assert wifi.state == config_entries.ConfigEntryState.LOADED
        address = wifi.data["address"]
        assert address.startswith("inkcard_") and code not in address
        sensors = er.async_entries_for_config_entry(registry, wifi.entry_id)
        assert len(sensors) == 12 and len({s.device_id for s in sensors}) == 1
        assert len(listeners) == 2 and state("temperature", address) == STATE_UNAVAILABLE
        await check_wifi(hass, wifi, code, state)
        hass.config.components.add("bluetooth")
        assert len(listeners) == 2
        timer = entry.runtime_data._expiry
        assert timer and not timer.cancelled()
        await hass.config_entries.async_remove(entry.entry_id)
        assert timer.cancelled() and list(listeners) == [OTHER]
        await hass.config_entries.async_remove(manual["result"].entry_id)
        await hass.async_block_till_done()
        assert not listeners and not hass.states.async_all()
    print("Core PASS | discovery, manual, replay, 24 entities, duplicate, foreign, expiry, cooling, unload")


async def check_wifi(hass, entry, code, state):
    # Run the real HA webhook dispatcher on loopback, including its local-only
    # check, request parsing, HTTP responses and the 12 published HA entities.
    from aiohttp import ClientSession, web
    from cryptography.hazmat.primitives.ciphers.aead import AESGCM
    import secrets

    route = entry.data["address"]
    aes = AESGCM(bytes.fromhex(code))

    async def dispatch(req):
        return await webhook.async_handle_webhook(hass, route, req)

    from homeassistant.helpers.http import KEY_HASS

    app = web.Application()
    app[KEY_HASS] = hass
    path = "/api/webhook/" + route
    app.router.add_route("*", path, dispatch)
    runner = web.AppRunner(app, access_log=None)
    await runner.setup()
    site = web.TCPSite(runner, "127.0.0.1", 0)
    await site.start()
    url = f"http://127.0.0.1:{runner.addresses[0][1]}{path}"

    async def send(client, usb=True, invalid=False, mixed=False, real=None):
        async with client.get(url) as r:
            challenge = await r.read()
        assert len(challenge) == 16 and challenge[:4] == b"ICW1"
        receipt, iv = secrets.token_bytes(16), secrets.token_bytes(12)
        data = bytearray(b"".join(pages()))
        data[9] = (3 if usb else 0) | (4 if invalid else 0)
        if mixed:
            data[21] ^= 1
        plain = receipt + (170).to_bytes(4, "little") + data
        if real is not None:
            plain = receipt + real
        packet = challenge + iv + aes.encrypt(iv, plain, challenge)
        async with client.post(url, data=packet[:-1]) as r:
            assert not await r.read()
        async with client.post(url, data=packet[:-1] + bytes([packet[-1] ^ 1])) as r:
            assert not await r.read()
        async with client.post(url, data=packet) as r:
            assert await r.read() == (b"" if mixed else b"ICW1" + receipt)
        async with client.post(url, data=packet) as r:
            assert not await r.read()
        await hass.async_block_till_done()

    async def send_firmware(sample):
        # Pass the temporary pairing key on stdin, never on a command line.
        sender = await asyncio.create_subprocess_exec(
            os.environ["INKCARD_HA_CLIENT"], str(runner.addresses[0][1]),
            stdin=asyncio.subprocess.PIPE,
        )
        async with asyncio.timeout(10):
            await sender.communicate(bytes.fromhex(code) + sample)
        assert sender.returncode == 0, sender.returncode
        await hass.async_block_till_done()

    try:
        async with ClientSession() as client:
            if file := os.environ.get("INKCARD_USB_PREVIEW"):
                from ink_home import decode

                capture = Path(file).read_bytes()
                fields, blocks = decode(capture, wire)
                payload = capture[8:12] + b"".join(blocks)
                if os.environ.get("INKCARD_HA_CLIENT"):
                    await send_firmware(payload)
                else:
                    await send(client, real=payload)
                for key, value in fields.items():
                    current = state(key, route)
                    if value is None:
                        assert current == STATE_UNAVAILABLE, key
                    elif isinstance(value, bool):
                        assert current == ("on" if value else "off"), key
                    else:
                        assert abs(float(current) - value) < .0001, key
                print("USB via Wi-Fi loopback PASS", len(fields), "entity mappings")
                entry.runtime_data._expiry.cancel()
                entry.runtime_data._expire_wifi()
                await hass.async_block_till_done()
            await send(client, mixed=True)
            assert state("temperature", route) == STATE_UNAVAILABLE
            if os.environ.get("INKCARD_HA_CLIENT"):
                await send_firmware((170).to_bytes(4, "little") + b"".join(pages()))
                assert state("temperature", route) == "-1.25"
                print("Firmware Wi-Fi PASS | native C client, authenticated HTTP receipt")
            await send(client)
            assert state("temperature", route) == "-1.25"
            assert state("iaq", route) != STATE_UNAVAILABLE
            assert state("usb", route) == state("charging", route) == "on"
            first = entry.runtime_data._expiry
            assert 145 < first.when() - hass.loop.time() <= 150
            await send(client, usb=False, invalid=True)
            assert first.cancelled()
            second = entry.runtime_data._expiry
            assert 1315 < second.when() - hass.loop.time() <= 1320
            assert state("temperature", route) == "-1.25" and state("usb", route) == "off"
            assert all(state(k, route) == STATE_UNAVAILABLE for k in
                       ("resistance", "iaq", "accuracy", "eco2", "tvoc"))
            second.cancel()
            entry.runtime_data._expire_wifi()
            await hass.async_block_till_done()
            assert state("temperature", route) == STATE_UNAVAILABLE
            await send(client)
            timer = entry.runtime_data._expiry
            assert await hass.config_entries.async_reload(entry.entry_id)
            assert timer.cancelled()
            await send(client)
            assert state("temperature", route) == "-1.25"
            await hass.config_entries.async_remove(entry.entry_id)
            async with client.get(url) as r:
                assert not await r.read()
        print("Wi-Fi PASS | 12 sensors, two cadences, atomic update, unavailable, reload and unload")
    finally:
        await runner.cleanup()


async def main() -> None:
    with tempfile.TemporaryDirectory() as folder:
        if package := os.environ.get("INKCARD_HA_ZIP"):
            from zipfile import ZipFile

            with ZipFile(package) as z:
                assert all(n.startswith("custom_components/inkcard/") and ".." not in n
                           for n in z.namelist())
                assert not z.testzip()
                z.extractall(folder)
        else:
            shutil.copytree(COMPONENT, Path(folder) / "custom_components" / DOMAIN)
        sys.path.insert(0, folder)
        hass = HomeAssistant(folder)
        try:
            await exercise(hass)
        finally:
            await hass.async_stop(force=True)
            sys.path.remove(folder)


if __name__ == "__main__":
    asyncio.run(main())
