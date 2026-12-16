"""UDP auto-discovery: the ESP32 broadcasts VC_DISCOVER_V1, we answer 'VC_HERE_V1 <http port>'."""
from __future__ import annotations

import asyncio
import logging
import socket

log = logging.getLogger("voice.discovery")

REQUEST = b"VC_DISCOVER_V1"


class _Proto(asyncio.DatagramProtocol):
    def __init__(self, http_port: int):
        self.reply = f"VC_HERE_V1 {http_port}".encode()
        self.transport = None

    def connection_made(self, transport):
        self.transport = transport

    def datagram_received(self, data, addr):
        if data.strip() == REQUEST:
            log.info("discovery request from %s", addr[0])
            self.transport.sendto(self.reply, addr)


async def start_discovery(udp_port: int, http_port: int):
    """Returns the transport (close it on shutdown) or None if the port is unavailable."""
    loop = asyncio.get_running_loop()
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    try:
        sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        sock.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
        sock.bind(("0.0.0.0", udp_port))
        sock.setblocking(False)
        transport, _ = await loop.create_datagram_endpoint(lambda: _Proto(http_port), sock=sock)
        log.info("UDP discovery listening on :%d (answers http port %d)", udp_port, http_port)
        return transport
    except OSError as e:
        sock.close()
        log.warning("UDP discovery disabled (%s). Set SERVER_HOST in wifi_config.h instead.", e)
        return None
