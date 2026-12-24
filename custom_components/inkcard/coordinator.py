"""One passive advertisement listener and one expiry timer per InkCard."""

from __future__ import annotations

from asyncio import TimerHandle
import logging
from time import monotonic

from homeassistant.components import bluetooth
from homeassistant.config_entries import ConfigEntry
from homeassistant.core import HomeAssistant, callback
from homeassistant.helpers.update_coordinator import DataUpdateCoordinator

from .const import DOMAIN
from .protocol import SERVICE_UUID, Readings, parse

_LOGGER = logging.getLogger(__name__)


class InkCoordinator(DataUpdateCoordinator[dict]):
    """Push only. No active scan, GATT connection or polling task."""

    def __init__(self, hass: HomeAssistant, entry: ConfigEntry) -> None:
        super().__init__(hass, _LOGGER, name=DOMAIN, config_entry=entry)
        self.address = entry.data["address"]
        self.data = {}
        self._samples = Readings()
        self._expiry: TimerHandle | None = None
        self._stop = bluetooth.async_register_callback(
            hass,
            self._advertisement,
            {"address": self.address, "connectable": False},
            bluetooth.BluetoothScanningMode.PASSIVE,
        )
        entry.async_on_unload(self._close)

    @callback
    def _advertisement(
        self,
        service_info: bluetooth.BluetoothServiceInfoBleak,
        change: bluetooth.BluetoothChange,
    ) -> None:
        if service_info.address != self.address:
            return
        packet = parse(service_info.service_data.get(SERVICE_UUID))
        if packet and self._samples.push(packet, service_info.time, monotonic()):
            self._publish()

    @callback
    def _publish(self) -> None:
        if self._expiry is not None:
            self._expiry.cancel()
            self._expiry = None
        now = monotonic()
        values, deadline = self._samples.active(now)
        if values != self.data:
            self.async_set_updated_data(values)
        if deadline is not None:
            self._expiry = self.hass.loop.call_later(max(0.01, deadline - now), self._publish)

    @callback
    def _close(self) -> None:
        self._stop()
        if self._expiry is not None:
            self._expiry.cancel()
            self._expiry = None
