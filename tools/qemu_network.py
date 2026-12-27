# SPDX-License-Identifier: GPL-3.0-or-later
"""Deterministic Ethernet peer for QEMU, with no external network traffic."""
import socket
import struct
import threading
import time
import tempfile
from pathlib import Path

from disks import DRIVES, INI, OUTPUT, image_bytes, seeds
from qemu import CCP_PROMPT, regression
from qemu_microemacs import send
from qemu_storage import make_card

PROMPT = b"MON> "
PEER_IP = bytes((10, 1, 2, 1))
BROADCAST_IP = b"\xff" * 4
BROADCAST_MAC = b"\xff" * 6
LEASE_IP = bytes((10, 1, 2, 42))
PEER_MAC = bytes.fromhex("025200123456")
FIXED_UTC = 1735689600
PAYLOAD = bytes((0, 128, 26, 165, 65, 10))


def checksum(data):
    if len(data) & 1:
        data += b"\0"
    total = sum(word[0] for word in struct.iter_unpack("!H", data))
    while total >> 16:
        total = (total >> 16) + (total & 0xffff)
    return ~total & 0xffff


class Peer:
    def __init__(self, wire):
        self.wire = wire
        self.sent = bytearray()
        self.queries = []
        self.sequence = 1000
        self.connection = None

    def exact(self, count):
        data = bytearray()
        while len(data) < count:
            chunk = self.wire.recv(count - len(data))
            if not chunk:
                return b""
            data += chunk
        return bytes(data)

    def ethernet(self, to, kind, body):
        packet = to + PEER_MAC + struct.pack("!H", kind) + body
        # Keep the single CDC transfer short of an exact USB packet boundary.
        packet = packet.ljust(60, b"\0")
        if len(packet) % 64 == 0:
            packet += b"\0"
        self.wire.sendall(struct.pack("!I", len(packet)) + packet)

    def ipv4(self, mac, ip, protocol, data):
        header = struct.pack("!BBHHHBBH4s4s", 0x45, 0, 20 + len(data), 1, 0, 64,
                             protocol, 0, PEER_IP, ip)
        header = header[:10] + struct.pack("!H", checksum(header)) + header[12:]
        self.ethernet(mac, 0x800, header + data)

    def udp(self, mac, ip, source, target, body):
        self.ipv4(mac, ip, 17, struct.pack("!HHHH", source, target, 8 + len(body), 0) + body)

    def tcp(self, mac, ip, target, ack, flags, body=b""):
        data = struct.pack("!HHIIBBHHH", 7000, target, self.sequence, ack, 0x50,
                           flags, 4096, 0, 0) + body
        pseudo = PEER_IP + ip + struct.pack("!BBH", 0, 6, len(data))
        data = data[:16] + struct.pack("!H", checksum(pseudo + data)) + data[18:]
        self.ipv4(mac, ip, 6, data)
        self.sequence += len(body) + bool(flags & (1 | 2))

    def dhcp(self, body):
        if len(body) < 244 or body[236:240] != bytes.fromhex("63825363"):
            return
        pos = 240
        while pos + 2 < len(body) and body[pos] != 255:
            code = body[pos]
            if code == 0:
                pos += 1
                continue
            size = body[pos + 1]
            if code == 53 and size == 1:
                kind = body[pos + 2]
                response = 2 if kind == 1 else 5 if kind == 3 else 0
                if response:
                    packet = bytearray(240)
                    packet[0:8] = bytes((2,)) + body[1:8]
                    packet[16:20] = LEASE_IP
                    packet[20:24] = PEER_IP
                    packet[28:44] = body[28:44]
                    packet[236:240] = body[236:240]
                    options = bytes((53, 1, response, 54, 4)) + PEER_IP
                    options += bytes((1, 4, 255, 255, 255, 0, 3, 4)) + PEER_IP
                    options += bytes((6, 4)) + PEER_IP + bytes((51, 4)) + struct.pack("!I", 86400)
                    self.queries.append("dhcp")
                    self.udp(BROADCAST_MAC, BROADCAST_IP, 67, 68, packet + options + b"\xff")
                return
            pos += 2 + size

    def handle(self, data):
        mac = data[6:12]
        kind = int.from_bytes(data[12:14], "big")
        if kind == 0x806 and data[20:22] == b"\0\1" and data[38:42] == PEER_IP:
            self.ethernet(mac, 0x806, data[14:20] + b"\0\2" + PEER_MAC + PEER_IP + mac + data[28:32])
            return
        if kind != 0x800 or data[30:34] not in (PEER_IP, BROADCAST_IP):
            return
        ip = data[26:30]
        end = 14 + int.from_bytes(data[16:18], "big")
        payload = data[14 + (data[14] & 15) * 4:end]
        if data[23] == 17 and len(payload) >= 8:
            source, target = struct.unpack_from("!HH", payload)
            body = payload[8:]
            if target == 67:
                self.dhcp(body)
            elif target == 53 and len(body) >= 17:
                self.queries.append("dns")
                reply = body[:2] + struct.pack("!HHHHH", 0x8180, 1, 1, 0, 0) + body[12:]
                reply += struct.pack("!HHHIH4s", 0xc00c, 1, 1, 60, 4, PEER_IP)
                self.udp(mac, ip, 53, source, reply)
            elif target == 123 and len(body) >= 48:
                self.queries.append("ntp")
                reply = bytearray(48)
                reply[0:2] = bytes((0x24, 1))
                reply[24:32] = body[40:48]
                struct.pack_into("!I", reply, 40, FIXED_UTC + 2208988800)
                self.udp(mac, ip, 123, source, reply)
        elif data[23] == 6 and len(payload) >= 20:
            source, target, sequence = struct.unpack_from("!HHI", payload)
            if target != 7000:
                return
            flags = payload[13]
            body = payload[(payload[12] >> 4) * 4:]
            if flags & 2:
                self.connection = (mac, ip, source, sequence + 1)
                self.tcp(mac, ip, source, sequence + 1, 0x12)
            elif body:
                self.sent.extend(body)
                self.connection = (mac, ip, source, sequence + len(body))
                self.tcp(mac, ip, source, sequence + len(body), 0x18, body)
            elif flags & 1:
                self.tcp(mac, ip, source, sequence + 1, 0x11)

    def disconnect(self):
        if not self.connection:
            raise ValueError("Peer has no TCP connection")
        self.tcp(*self.connection, 0x11)

    def run(self):
        while prefix := self.exact(4):
            data = self.exact(struct.unpack("!I", prefix)[0])
            if not data:
                break
            self.handle(data)


def main():
    with tempfile.TemporaryDirectory(dir="build") as tmp:
        work = Path(tmp)
        images = {name: OUTPUT / "DISKS" / name for name in DRIVES.values()}
        system = work / DRIVES["A"]
        system.write_bytes(image_bytes({**seeds("A"), "NETPROBE.ARM": Path("build/monitor/netprobe.ARM").read_bytes()}))
        images[DRIVES["A"]] = system

        def dialogue(proc, selector, transcript):
            def command(text, marker=PROMPT):
                return send(proc, selector, transcript, text + b"\r", marker)

            def wait_link(check_time=False):
                deadline = time.monotonic() + 20
                while time.monotonic() < deadline:
                    status = command(b"NET STATUS") if check_time else b"TIME synchronized"
                    aux = command(b"AUX STATUS")
                    if b"CTS=1 RTS=1" in aux and b"TIME synchronized" in status:
                        return
                    time.sleep(.3)
                raise ValueError(f"TCP or NTP failed: {status!r}; {aux!r}")

            command(b"MON")
            wait_link(check_time=True)
            expected_day = (FIXED_UTC - 252460800) // 86400 + 1
            if f"CP/M day {expected_day} 00:00".encode() not in command(b"TIME"):
                raise ValueError("NTP time is not visible through the CP/M wall clock")
            command(b"CONT", CCP_PROMPT)
            if b"AUX TCP PASS" not in command(b"NETPROBE TCP", CCP_PROMPT):
                raise ValueError("BDOS 3/4 TCP exchange failed")
            command(b"MON")
            peer.disconnect()
            deadline = time.monotonic() + 4
            while time.monotonic() < deadline:
                if b"CTS=0 RTS=0" in command(b"AUX STATUS"):
                    break
                time.sleep(.1)
            else:
                raise ValueError("TCP peer disconnect did not clear line status")

            command(b"AUX TCP CONNECT 10.1.2.99 7000")
            command(b"CONT", CCP_PROMPT)
            if b"AUX OFFLINE PASS" not in command(b"NETPROBE DROP", CCP_PROMPT):
                raise ValueError("Disconnected BDOS reader/writer failed")
            command(b"MON")
            command(b"AUX TCP CONNECT peer.example 7000")
            wait_link()
            command(b"CONT", CCP_PROMPT)
            if b"AUX TCP PASS" not in command(b"NETPROBE TCP", CCP_PROMPT):
                raise ValueError("BDOS 3/4 TCP reconnect failed")

        for mode in ("static", "dhcp"):
            config = work / "CPM.INI"
            ntp = "10.1.2.1" if mode == "static" else "clock.example"
            config.write_text(INI + f"\n[network]\ninterface=ethernet\naddressing={mode}\n"
                              "ip=10.1.2.42\nnetmask=255.255.255.0\ngateway=10.1.2.1\ndns=10.1.2.1\n"
                              f"ntp_server={ntp}\n[aux]\ntransport=tcp\nhost=peer.example\nport=7000\n",
                              encoding="ascii")
            card = work / f"{mode}.img"
            make_card(card, images, config=config)
            wire, guest = socket.socketpair()
            with wire, guest:
                peer = Peer(wire)
                thread = threading.Thread(target=peer.run, daemon=True)
                thread.start()
                try:
                    devices = ("-netdev", f"socket,id=peer,fd={guest.fileno()}", "-device", "usb-net,netdev=peer",
                               "-object", f"filter-dump,id=trace,netdev=peer,file=build/network-{mode}.pcap")
                    regression("ccp", card=card, devices=devices, descriptors=(guest.fileno(),), dialogue=dialogue,
                               log=Path(f"build/network-{mode}-uart.log"))
                finally:
                    guest.close()
                    thread.join(timeout=2)
                if mode == "dhcp" and "dhcp" not in peer.queries:
                    raise ValueError("DHCP profile did not request a lease")
                if peer.sent != PAYLOAD * 2 or "dns" not in peer.queries or "ntp" not in peer.queries:
                    raise ValueError(f"Peer saw {peer.sent!r} and queries {peer.queries!r}")
    print("PASS QEMU Ethernet, DNS, NTP and native TCP auxiliary bytes")


if __name__ == "__main__":
    main()
