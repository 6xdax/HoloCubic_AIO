#!/usr/bin/env python3
"""通过 USB 串口向 HoloCubic 上传水族箱素材。"""

import argparse
from pathlib import Path
import re
import struct
import sys
from time import monotonic
import zlib


DEFAULT_ASSETS = Path(__file__).resolve().parents[1] / "放置到内存卡" / "aquarium" / "realistic"
ASSET_NAMES = (
    "water.rgb565",
    "rock.mask",
    *(f"fish_{index:02d}.r565a" for index in range(13)),
    *(f"habitat_{index:02d}.r565a" for index in range(5)),
)
FIXED_SIZES = {"water.rgb565": 28800, "rock.mask": 1800}
SPRITE_HEADER = struct.Struct("<4sHH")
MAX_SPRITE_SIDE = 240
SPRITE_BUDGET = 24576

BAUDRATE = 115200
CHUNK_SIZE = 128
FILE_HEADER = struct.Struct("<BII")
PROBE_TIMEOUT = 12.0
PROBE_INTERVAL = 0.5
REPLY_TIMEOUT = 10.0
COMMIT_TIMEOUT = 20.0
READ_SIZE = 256
REPLY_TAIL_SIZE = 64
REPLY_PATTERN = re.compile(
    rb"!HCTF1 (HERE|READY|OK|DONE(?: RESTART)?|ERR [A-Z0-9_]{1,32})\r?\n"
)
DEVICE_ERRORS = {
    "NO_CARD": "设备未检测到可用的 TF 卡",
    "PREPARE": "设备无法准备素材暂存区",
    "BAD_PACKET": "设备拒绝了数据包",
    "BAD_FILE": "设备拒绝了素材文件",
    "WRITE": "设备写入 TF 卡失败",
    "VERIFY": "设备回读 CRC 校验失败",
    "COMMIT": "设备提交素材包失败",
    "TIMEOUT": "设备等待数据超时",
}


class UploadError(Exception):
    """The upload could not proceed."""


def sprite_pixel_bytes(name, header):
    if len(header) != SPRITE_HEADER.size:
        raise UploadError(f"{name} 的 R5A1 文件头不足 {SPRITE_HEADER.size} 字节。")
    magic, width, height = SPRITE_HEADER.unpack(header)
    if magic != b"R5A1":
        raise UploadError(f"{name} 的文件头标识应为 R5A1。")
    if not (1 <= width <= MAX_SPRITE_SIDE and 1 <= height <= MAX_SPRITE_SIDE):
        raise UploadError(f"{name} 的宽高均须为 1–{MAX_SPRITE_SIDE}，实际为 {width}×{height}。")
    return width * height * 3


def load_pack(directory):
    try:
        paths = {path.name: path for path in directory.iterdir() if path.name in ASSET_NAMES}
    except OSError as error:
        raise UploadError(f"无法读取素材目录 {directory}。{error}") from error
    if "water.rgb565" not in paths:
        raise UploadError(f"素材目录 {directory} 缺少必需文件 water.rgb565。")

    pack = []
    sprite_total = 0
    for asset_id, name in enumerate(ASSET_NAMES):
        path = paths.get(name)
        if path is None:
            continue
        try:
            with path.open("rb") as source:
                header = b""
                expected_size = FIXED_SIZES.get(name)
                if expected_size is None:
                    header = source.read(SPRITE_HEADER.size)
                    expected_size = sprite_pixel_bytes(name, header)
                    sprite_total += expected_size
                data = source.read(expected_size + 1)
        except OSError as error:
            raise UploadError(f"无法读取素材 {path}。{error}") from error

        if len(data) != expected_size:
            actual = len(header) + len(data)
            actual_text = f"至少 {actual}" if len(data) > expected_size else str(actual)
            raise UploadError(
                f"{name} 大小应为 {len(header) + expected_size} 字节，实际 {actual_text} 字节。"
            )
        if sprite_total > SPRITE_BUDGET:
            raise UploadError(
                f"加入 {name} 后贴图像素数据共 {sprite_total} 字节，超过 {SPRITE_BUDGET} 字节上限。"
            )
        pack.append((asset_id, name, header + data))
    return pack


class UploadProtocol:
    def __init__(self, connection):
        self.connection = connection
        self.buffer = bytearray()

    def _write(self, packet, operation):
        written = self.connection.write(packet)
        if written != len(packet):
            raise UploadError(f"{operation}时串口写入不完整（{written}/{len(packet)} 字节）。")

    def _receive(self, expected, deadline, operation):
        while True:
            match = REPLY_PATTERN.search(self.buffer)
            if match is not None:
                reply = match.group(1)
                del self.buffer[:match.end()]
                if reply.startswith(b"ERR "):
                    code = reply[4:].decode("ascii")
                    message = DEVICE_ERRORS.get(code, "设备返回未知错误")
                    raise UploadError(f"{operation}失败，{message}（{code}）。")
                if reply in expected:
                    return reply
                continue

            # Keep enough bytes for a split reply, even during uninterrupted boot logs.
            del self.buffer[:-REPLY_TAIL_SIZE]
            if monotonic() >= deadline:
                return None
            available = min(READ_SIZE, self.connection.in_waiting or 1)
            self.buffer.extend(self.connection.read(available))

    def probe(self):
        deadline = monotonic() + PROBE_TIMEOUT
        while monotonic() < deadline:
            self._write(b"!HCTF1?\n", "探测设备")
            next_probe = min(deadline, monotonic() + PROBE_INTERVAL)
            if self._receive((b"HERE",), next_probe, "探测设备") is not None:
                return
        raise UploadError(
            f"{PROBE_TIMEOUT:g} 秒内未收到上传接口的回复。请确认串口，并回到 AIO 主菜单或打开 Realistic。"
        )

    def exchange(self, packet, expected, operation, timeout=REPLY_TIMEOUT):
        self._write(packet, operation)
        reply = self._receive(expected, monotonic() + timeout, operation)
        if reply is None:
            raise UploadError(f"{operation}时等待设备回复超时（{timeout:g} 秒）。")
        return reply


def transfer_pack(connection, pack):
    protocol = UploadProtocol(connection)
    protocol.probe()
    protocol.exchange(b"!HCTF1+\n", (b"READY",), "准备上传")
    for asset_id, name, payload in pack:
        size = len(payload)
        print(f"正在上传 {name}（{size} 字节）。", flush=True)
        header = FILE_HEADER.pack(asset_id, size, zlib.crc32(payload))
        protocol.exchange(b"F" + header, (b"OK",), f"发送 {name} 的文件头")
        for offset in range(0, size, CHUNK_SIZE):
            chunk = payload[offset:offset + CHUNK_SIZE]
            packet = b"D" + bytes((len(chunk),)) + chunk
            operation = f"写入 {name}（{offset + len(chunk)}/{size} 字节）"
            protocol.exchange(packet, (b"OK",), operation)
    print("正在提交素材包。", flush=True)
    return protocol.exchange(b"C", (b"DONE", b"DONE RESTART"), "提交素材包", COMMIT_TIMEOUT)


def upload(port, pack):
    try:
        import serial
    except ImportError as error:
        raise UploadError("无法加载 pyserial。请运行 python -m pip install pyserial==3.5。") from error

    connection = serial.Serial(baudrate=BAUDRATE, timeout=0.05, write_timeout=0.5)
    connection.port = port
    connection.dtr = False
    connection.rts = False
    try:
        try:
            connection.open()
        except serial.SerialException as error:
            raise UploadError(
                f"无法打开串口 {port}。请检查 USB 连接，并关闭占用串口的监视器或其他工具。{error}"
            ) from error

        print(f"正在通过 {port}（{BAUDRATE} 波特）探测 HoloCubic。", flush=True)
        return transfer_pack(connection, pack)
    except serial.SerialException as error:
        raise UploadError(f"{port} 串口通信失败。{error}") from error
    finally:
        connection.close()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", default="COM3", help="USB 串口（默认 COM3）")
    parser.add_argument(
        "--assets", type=Path, default=DEFAULT_ASSETS,
        help="直接包含 water.rgb565 的目录（默认使用项目的 放置到内存卡/aquarium/realistic）",
    )
    args = parser.parse_args()
    try:
        pack = load_pack(args.assets)
        print(f"素材目录 {args.assets} 已通过预检，共 {len(pack)} 个文件。", flush=True)
        result = upload(args.port, pack)
    except UploadError as error:
        print(f"错误：{error}", file=sys.stderr)
        return 1
    except KeyboardInterrupt:
        print("\n上传已中断。", file=sys.stderr)
        return 130

    if result == b"DONE RESTART":
        print("素材包已写入。请重新进入 Realistic 以加载新素材。")
    else:
        print("素材包已写入 TF 卡并通过校验。")
    return 0


if __name__ == "__main__":
    sys.exit(main())
