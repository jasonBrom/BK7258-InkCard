"""Decode InkCard environmental broadcasts without a Bluetooth or HA dependency."""

from __future__ import annotations

from dataclasses import dataclass
from math import isfinite

SERVICE_UUID = "ccf62254-4b46-4193-9159-9dfea61f0db2"
# One page every 4 s on USB, 8 s on battery. Expire independent pages
# even if the receiver is still hearing a different part of the cycle.
MAX_AGE = 90.0


@dataclass(frozen=True, slots=True)
class Packet:
    """A single versioned 10-byte page. Missing values are deliberate."""

    page: int
    sequence: int
    fields: dict[str, float | int | bool | None]
    climate_only: bool = False


def parse(data: bytes | None) -> Packet | None:
    """Accept only version 1 pages with plausible units and reserved bits."""

    if not isinstance(data, (bytes, bytearray)) or len(data) != 10:
        return None
    tag, seq = data[:2]
    if tag == 0x10:
        temp = int.from_bytes(data[2:4], "little", signed=True)
        humidity = int.from_bytes(data[4:6], "little")
        pressure = int.from_bytes(data[6:9], "little")
        flags = data[9]
        if (
            not -4000 <= temp <= 8500
            or humidity > 10000
            or not 30000 <= pressure <= 110000
            or flags & 0xF8
            or flags & 3 == 2
        ):
            return None
        return Packet(
            0,
            seq,
            {
                "temperature": temp / 100,
                "humidity": humidity / 100,
                "pressure": pressure / 100,
                "usb": bool(flags & 1),
                "charging": bool(flags & 2),
            },
            bool(flags & 4),
        )
    if tag == 0x11:
        status = int.from_bytes(data[2:4], "little")
        tvoc = int.from_bytes(data[4:7], "little")
        eco2 = int.from_bytes(data[7:10], "little")
        accuracy = status >> 14
        value = status & 0x3FFF
        if status == 0xFFFF:
            if tvoc != 0xFFFFFF or eco2 != 0xFFFFFF:
                return None
            accuracy = 0
        elif accuracy == 0 or value > 5000:
            return None
        if eco2 != 0xFFFFFF and not 0 < eco2 <= 1_000_000:
            return None
        return Packet(
            1,
            seq,
            {
                "iaq": value / 10 if accuracy else None,
                "accuracy": accuracy,
                "tvoc": tvoc if tvoc != 0xFFFFFF else None,
                "eco2": eco2 if eco2 != 0xFFFFFF else None,
            },
        )
    if tag == 0x12:
        mv = int.from_bytes(data[2:4], "little")
        height = int.from_bytes(data[4:7], "little", signed=True)
        ohm10 = int.from_bytes(data[7:10], "little")
        if (
            (mv != 0xFFFF and not 2500 <= mv <= 4500)
            or (height != -0x800000 and not -100000 <= height <= 200000)
            or not ohm10
        ):
            return None
        return Packet(
            2,
            seq,
            {
                "voltage": mv / 1000 if mv != 0xFFFF else None,
                "altitude": height / 10 if height != -0x800000 else None,
                "resistance": ohm10 / 100 if ohm10 != 0xFFFFFF else None,
            },
        )
    return None


class Readings:
    """Keep page lifetimes separate. A repeat from another proxy is not a sample."""

    def __init__(self) -> None:
        self._pages: dict[int, tuple[float, Packet]] = {}
        self._gas_invalidated = float("-inf")

    def push(self, packet: Packet, observed: float, now: float) -> bool:
        """Use HA's monotonic observation time, including during startup replay."""
        if not isfinite(observed) or not -1 <= now - observed < MAX_AGE:
            return False
        previous = self._pages.get(packet.page)
        if previous and (observed <= previous[0] or packet == previous[1]):
            return False
        self._pages[packet.page] = (min(observed, now), packet)
        if packet.climate_only:
            self._gas_invalidated = max(self._gas_invalidated, observed)
        return True

    def active(self, now: float) -> tuple[dict, float | None]:
        """Return only live values and the deadline of the earliest pending expiry."""
        values = {}
        deadline = None
        for stamp, packet in self._pages.values():
            expires = stamp + MAX_AGE
            if expires <= now:
                continue
            deadline = expires if deadline is None else min(deadline, expires)
            for key, value in packet.fields.items():
                if value is None:
                    continue
                if stamp <= self._gas_invalidated and key in {
                    "iaq", "accuracy", "tvoc", "eco2", "resistance"
                }:
                    continue
                values[key] = value
        return values, deadline
