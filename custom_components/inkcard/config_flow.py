"""Connect a local InkCard over Wi-Fi or a user-enabled Bluetooth broadcast."""

from __future__ import annotations

import secrets
from time import monotonic
from typing import Any

import voluptuous as vol

from homeassistant import config_entries
from homeassistant.components import bluetooth
from homeassistant.config_entries import ConfigFlowResult

from .const import DOMAIN
from .protocol import MAX_AGE, SERVICE_UUID, parse
from .wifi import wifi_address


def _valid(info: bluetooth.BluetoothServiceInfoBleak) -> bool:
    return (
        -1 <= monotonic() - info.time < MAX_AGE
        and parse(info.service_data.get(SERVICE_UUID)) is not None
    )


def _title(address: str) -> str:
    return f"InkCard {address.replace(':', '')[-6:]}"


class InkCardFlow(config_entries.ConfigFlow, domain=DOMAIN):
    """Pin the Bluetooth address only after the user selects or confirms it."""

    VERSION = 1
    _pairing_code: str | None = None

    async def async_step_wifi(
        self, user_input: dict[str, Any] | None = None
    ) -> ConfigFlowResult:
        """Show the generated code only in this user's pending setup flow."""
        if self._pairing_code is None:
            self._pairing_code = secrets.token_hex(32)
        if user_input is None:
            return self.async_show_form(
                step_id="wifi",
                data_schema=vol.Schema({}),
                description_placeholders={"code": self._pairing_code},
            )
        address = wifi_address(bytes.fromhex(self._pairing_code))
        await self.async_set_unique_id(address)
        self._abort_if_unique_id_configured()
        return self.async_create_entry(
            title=f"InkCard Wi-Fi {address[-6:].upper()}",
            data={"address": address, "transport": "wifi", "key": self._pairing_code},
        )

    async def async_step_bluetooth(
        self, discovery_info: bluetooth.BluetoothServiceInfoBleak
    ) -> ConfigFlowResult:
        if not _valid(discovery_info):
            return self.async_abort(reason="unsupported")
        address = discovery_info.address
        await self.async_set_unique_id(address)
        self._abort_if_unique_id_configured()
        self.context["title_placeholders"] = {"name": _title(address)}
        return await self.async_step_bluetooth_confirm()

    async def async_step_bluetooth_confirm(
        self, user_input: dict[str, Any] | None = None
    ) -> ConfigFlowResult:
        address = self.unique_id
        if not address:
            return self.async_abort(reason="unsupported")
        if user_input is not None:
            return self.async_create_entry(title=_title(address), data={"address": address})
        return self.async_show_form(
            step_id="bluetooth_confirm",
            description_placeholders={"name": _title(address), "address": address},
        )

    async def async_step_user(
        self, user_input: dict[str, Any] | None = None
    ) -> ConfigFlowResult:
        known = self._async_current_ids(include_ignore=False)
        found = {
            item.address: f"{_title(item.address)} ({item.address})"
            for item in (bluetooth.async_discovered_service_info(self.hass, connectable=False)
                         if "bluetooth" in self.hass.config.components else ())
            if item.address not in known and _valid(item)
        }
        found = {"wifi": "Wi-Fi", **found}
        if user_input is not None:
            address = user_input["address"]
            if address == "wifi":
                return await self.async_step_wifi()
            if address not in found:
                return self.async_abort(reason="no_devices_found")
            await self.async_set_unique_id(address, raise_on_progress=False)
            self._abort_if_unique_id_configured()
            return self.async_create_entry(title=_title(address), data={"address": address})
        return self.async_show_form(
            step_id="user",
            data_schema=vol.Schema({vol.Required("address"): vol.In(found)}),
        )
