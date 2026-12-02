"""Portable original record reader/patch encoder; never executes IL."""
import struct

def text(value):
    payload = value.encode("utf-8")
    count = len(payload)
    prefix = bytearray()
    while count >= 128:
        prefix.append((count & 127) | 128)
        count >>= 7
    prefix.append(count)
    return bytes(prefix) + payload

class Reader:
    def __init__(self, payload):
        self.payload = payload
        self.position = 0
        self.source_file = ""
        self.declarations = {}

    def take(self, count):
        result = self.payload[self.position:self.position + count]
        assert len(result) == count
        self.position += count
        return result

    def number(self):
        return struct.unpack("<i", self.take(4))[0]

    def string(self):
        count = shift = 0
        while True:
            byte = self.take(1)[0]
            count |= (byte & 127) << shift
            if byte < 128:
                return self.take(count).decode("utf-8")
            shift += 7
            assert shift <= 28

    def methods(self):
        assert self.take(11) == b"YObjectCode" and self.number() == -11
        self.string()
        for _ in range(11):
            self.number()
        for _ in range(self.number()):
            self.string()
        while self.string():
            self.string()
            self.number()
        while self.string():
            self.string()
            self.number()
            self.number()
            kind = self.take(1)[0]
            self.number()
            if kind == 1:
                self.string()
                for _ in range(self.number()):
                    self.string()
                continue
            if kind in (2, 3):
                continue
            assert kind == 0, "Unexpected type kind"
            for _ in range(11):
                self.number()
            self.number()
            self.string()
            if self.number():
                self.string()
            while self.number() >= 0:
                self.string()
                self.string()
            for _ in range(self.number()):
                self.string()
                for _ in range(self.number()):
                    self.number()
                    self.string()
                    self.string()
        result = {}
        method = None
        while True:
            start = self.position
            kind = self.take(1)[0]
            if kind == 2:
                assert method is None and self.position == len(self.payload)
                return result
            if kind == 5:
                name = self.string()
                result_type = self.string()
                arguments = [(self.string(), self.string()) for _ in range(self.number())]
                self.declarations[name] = {"start": start, "end": self.position,
                                           "name": name, "return_type": result_type,
                                           "arguments": arguments}
                continue
            if kind == 0:
                name = self.string()
                method = {"start": self.position, "records": []}
                result[name] = method
                continue
            if kind == 1:
                method["end"] = start
                method = None
                continue
            assert method is not None
            record = {"kind": kind, "integers": [], "strings": []}
            if kind in (3, 4):
                record["integers"] = [self.number()]
                record["strings"] = [self.string() for _ in range(2 if kind == 4 else 1)]
            elif kind == 6:
                record["integers"] = [self.number()]
            elif kind == 21:
                record["strings"] = [self.string()]
            elif kind not in (20, 22, 23):
                assert 7 <= kind <= 19
                marker = self.string()
                if marker:
                    self.source_file = marker
                record.update(marker=marker, file=self.source_file, line=self.number(), column=self.number(),
                              opcode=struct.unpack("<H", self.take(2))[0])
                if kind == 8:
                    record["strings"] = [self.string(), self.string()]
                elif kind in (9, 11, 17):
                    record["integers"] = [self.number()]
                elif kind in (10, 13, 18):
                    record["strings"] = [self.string()]
                elif kind in (12, 14):
                    record["strings"] = [self.string() for _ in range(2 if kind == 12 else 1)]
                    record["strings"] += [self.string() for _ in range(self.number())]
                elif kind in (15, 16):
                    self.take(8 if kind == 15 else 4)
                elif kind == 19:
                    record["integers"] = [self.number() for _ in range(self.number())]
            record["raw"] = self.payload[start:self.position]
            method["records"].append(record)

def encode(record):
    kind = record["kind"]
    if kind == 4:
        return bytes([kind]) + struct.pack("<i", record["integers"][0]) + b"".join(map(text, record["strings"]))
    result = bytes([kind]) + text(record["marker"])
    result += struct.pack("<iiH", record["line"], record["column"], record["opcode"])
    if kind in (9, 17):
        result += struct.pack("<i", record["integers"][0])
    elif kind in (10, 13, 18):
        result += text(record["strings"][0])
    elif kind == 8:
        result += b"".join(map(text, record["strings"]))
    else:
        assert kind == 7
    return result
