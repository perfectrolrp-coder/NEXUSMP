#!/usr/bin/env python3
"""Read and reconcile immutable NEXUS-MP scene captures (ME1 or ME2).

No graphics, engine-specific models, or third-party game protocol.
Call fetch_scene with a session's synchronous, authenticated exchange function.
"""
from dataclasses import dataclass
import math
import re

MAX_ROWS = 256 + 512 + 4096 + 8192
MAX_BYTES = 1024 * 1024
ROW_WIDTH = {"P": 18, "V": 31, "O": 10, "D": 17}
FLOAT_FIELDS = {"P": (4, 5, 6, 7, 9, 10), "V": (3, 4, 5, 6, 9, 12, 13, 14),
                "O": range(3, 10), "D": range(6, 14)}


class SceneError(RuntimeError):
    pass


@dataclass(frozen=True)
class Scene:
    serial: int
    world: int
    interior: int
    # Each validated row is a tuple of wire fields; extended text stays hex.
    rows: tuple

    def by_identity(self):
        # P IDs are reused. V/O/D IDs are monotonic within one server lifetime.
        return {(r[0], int(r[1]), int(r[2]) if r[0] == "P" else 0): r
                for r in self.rows}

    def delta(self, previous=None):
        """Added, removed, changed. Reset previous on reconnect/server restart."""
        old = previous.by_identity() if previous else {}
        new = self.by_identity()
        if previous and (previous.world, previous.interior) != (self.world, self.interior):
            return tuple(new.values()), tuple(old.values()), ()
        return (tuple(new[k] for k in new if k not in old),
                tuple(old[k] for k in old if k not in new),
                tuple(new[k] for k in new if k in old and new[k] != old[k]))


def _integer(field, signed=False):
    if not re.fullmatch(r"-?[0-9]+" if signed else r"[0-9]+", field):
        raise SceneError("Invalid integer in scene")
    value = int(field)
    if value < -(2**63) or value >= 2**64:
        raise SceneError("Integer outside scene range")
    return value


def _row(line):
    fields = tuple(line.split(" "))
    kind = fields[0]
    if kind not in ROW_WIDTH or len(fields) != ROW_WIDTH[kind] or not all(fields):
        raise SceneError("Invalid scene row")
    identity = _integer(fields[1])
    if (kind == "P" and identity >= 256) or (kind != "P" and not 1 <= identity <= 1000000):
        raise SceneError("Invalid entity ID")
    if kind == "P" and (not _integer(fields[2]) or not re.fullmatch(r"[A-Za-z0-9_\[\]()$@.=]{3,24}", fields[3])):
        raise SceneError("Invalid player identity")
    hex_index = len(fields) - 1 if kind in ("V", "D") else -1
    for i in range(2, len(fields)):
        value = fields[i]
        if kind == "P" and i == 3:
            continue
        if i == hex_index:
            max_hex = 64 if kind == "V" else 288
            if value != "-" and (len(value) > max_hex or len(value) % 2 or not re.fullmatch(r"[0-9a-fA-F]+", value)):
                raise SceneError("Invalid scene byte string")
            continue
        if i in FLOAT_FIELDS[kind]:
            try:
                number = float(value)
            except ValueError as e:
                raise SceneError("Invalid scene float") from e
            if not math.isfinite(number):
                raise SceneError("Non-finite scene float")
        else:
            _integer(value, signed=True)
    return fields


def parse_page(response):
    if not response.isascii() or len(response) > 1200 or any(ord(c)<32 and c!="\n" for c in response):
        raise SceneError("Invalid scene datagram")
    lines = response.split("\n")
    header = lines[0].split(" ")
    if header[:2] != ["ME1", "SCENE"]:
        raise SceneError(response)
    if len(header) != 9:
        raise SceneError("Invalid scene header")
    serial, index, nxt, world, interior, total, count = map(_integer, header[2:])
    if not serial or index >= MAX_ROWS or (nxt != 0 and nxt != index + 1):
        raise SceneError("Invalid scene cursor")
    if world > 1000000 or interior > 255 or not 1 <= total <= MAX_ROWS or not 1 <= count <= 16 or count != len(lines)-1 or count > total:
        raise SceneError("Invalid scene dimensions or row count")
    return (serial, index, nxt, world, interior, total), tuple(map(_row, lines[1:]))


def fetch_scene(exchange, token):
    """Return a complete scene only, never partially reconciled state.

    A failed transfer is discarded; a server-side capture then expires on its own.
    A transport timeout is not retried here: ME2 owns its retransmission policy.
    """
    serial = index = 0
    expected = None
    rows = []
    seen = set()
    body_bytes = 0
    for _ in range(MAX_ROWS):
        response = exchange(f"SCENE {token} {serial} {index}")
        h, page = parse_page(response)
        got_serial, got_index, nxt, world, interior, total = h
        info = (got_serial, world, interior, total)
        if expected is None:
            expected = info
            serial = got_serial
        if expected != info or got_index != index:
            raise SceneError("Mixed or out-of-order scene")
        for row in page:
            key = (row[0], int(row[1]))
            if key in seen:
                raise SceneError("Duplicate entity in scene")
            seen.add(key)
            body_bytes += len(" ".join(row))+1
            rows.append(row)
        if len(rows) > total or body_bytes > MAX_BYTES:
            raise SceneError("Scene exceeded declared or supported limits")
        if not nxt:
            if len(rows) != total:
                raise SceneError("Incomplete scene")
            if exchange(f"SCENEEND {token} {serial}") != "ME1 OK":
                raise SceneError("Scene expired or changed dimensions before completion")
            return Scene(serial, world, interior, tuple(rows))
        if len(rows) >= total:
            raise SceneError("Unexpected continuation")
        index = nxt
    raise SceneError("Too many scene pages")
