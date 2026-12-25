"""Local push for InkCard. Only complete, fresh, authenticated reports reach HA."""

from __future__ import annotations

import asyncio
import hashlib
import secrets
from time import monotonic
from typing import Callable

from aiohttp import web
from cryptography.exceptions import InvalidTag
from cryptography.hazmat.primitives.ciphers.aead import AESGCM

from .protocol import Readings, parse

# One BLE page set without the three advertisement headers. One TCP connection.
MAGIC = b"ICW1"
WIRE_BYTES = 16 + 12 + 16 + 4 + 30 + 16  # header, nonce, receipt, serial, pages, tag
CHALLENGE_LIFETIME = 12
USB_AGE = 150
BATTERY_AGE = 1320


def wifi_address(key: bytes) -> str:
    """Public routing ID, unrelated to the station MAC or a user's HA account."""
    return "inkcard_" + hashlib.sha256(key).hexdigest()[:16]


def decode_pages(raw: bytes) -> dict | None:
    """Reject a mixed or truncated reading rather than retain last cycle's gas data."""
    if len(raw) != 34:
        return None
    serial = int.from_bytes(raw[:4], "little")
    if not serial:
        return None
    group = Readings()
    for i in range(3):
        page = parse(raw[4 + 10 * i:14 + 10 * i])
        if (page is None or page.page != i or page.sequence != (serial * 3 + i) % 256
                or not group.push(page, 1.0, 1.0)):
            return None
    return group.active(1.0)[0]


def reply(body: bytes = b"") -> web.Response:
    # An unregistered HA webhook can also return HTTP 200. The card requires the
    # unique receipt it placed *inside* the authenticated plaintext.
    return web.Response(body=body, headers={"Cache-Control": "no-store"})


class WifiReceiver:
    """Per-entry, one-use challenges with a bounded, in-memory lifetime."""

    def __init__(self, key: bytes, deliver: Callable[[dict], None]) -> None:
        if len(key) != 32 or len(set(key)) == 1:
            raise ValueError("Invalid InkCard setup key")
        self.address = wifi_address(key)
        self._aes = AESGCM(key)
        self._challenges: dict[bytes, float] = {}
        self._deliver = deliver
        self._closed = False

    def close(self) -> None:
        self._closed = True
        self._challenges.clear()

    async def handle(self, hass, webhook_id: str, request: web.Request) -> web.Response:
        if self._closed or webhook_id != self.address:
            return reply()
        if request.method == "GET":
            if request.content_length not in (None, 0):
                return reply()
            now = monotonic()
            self._challenges = {c: t for c, t in self._challenges.items() if t > now}
            if len(self._challenges) >= 8:
                return reply()
            challenge = MAGIC + secrets.token_bytes(12)
            self._challenges[challenge] = now + CHALLENGE_LIFETIME
            return reply(challenge)
        if (request.method != "POST" or request.content_length != WIRE_BYTES
                or request.content_type != "application/octet-stream"
                or "Content-Encoding" in request.headers):
            return reply()
        try:
            async with asyncio.timeout(4):
                raw = await request.content.readexactly(WIRE_BYTES)
        except (asyncio.IncompleteReadError, ConnectionError, TimeoutError):
            return reply()
        header = raw[:16]
        if self._closed or self._challenges.get(header, 0) <= monotonic():
            return reply()
        try:
            msg = self._aes.decrypt(raw[16:28], raw[28:], header)
        except InvalidTag:
            return reply()
        # No await from the membership check through consumption and publish.
        del self._challenges[header]
        values = decode_pages(msg[16:])
        if values is None:
            return reply()
        self._deliver(values)
        return reply(MAGIC + msg[:16])
