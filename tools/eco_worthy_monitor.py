import asyncio
import json
import struct
from pathlib import Path
from bleak import BleakClient

CONFIG_FILE = Path("batteries.json")

WRITE_UUID = "00000002-0000-1000-8000-00805f9b34fb"
NOTIFY_UUID = "00000003-0000-1000-8000-00805f9b34fb"


def build_frame(cmd: int, data: bytes = b"") -> bytes:
    body = bytes([cmd, len(data)]) + data
    cs = sum(body) & 0xFFFF
    return bytes([0xAA]) + body + cs.to_bytes(2, "little")


def parse_frame(buf: bytes) -> tuple[int, bytes]:
    if len(buf) < 5 or buf[0] != 0xAA:
        raise ValueError(f"Invalid header/length: {buf.hex(' ')}")
    n = buf[2]
    if len(buf) < 5 + n:
        raise ValueError(f"Truncated frame ({len(buf)} < {5 + n}): {buf.hex(' ')}")
    payload = buf[3 : 3 + n]
    cs_actual = int.from_bytes(buf[3 + n : 5 + n], "little")
    cs_expect = sum(buf[1 : 3 + n]) & 0xFFFF
    if cs_actual != cs_expect:
        raise ValueError(f"Checksum mismatch: got {cs_actual:#06x}, expected {cs_expect:#06x}")
    return buf[1], payload


def decode_0x21(data: bytes) -> dict:
    """Decode 0x21 Battery Info payload."""
    if len(data) < 26:
        return {"raw_0x21": data.hex(" ")}
    voltage_mv, current_ma, soc, soh, rem_mah, full_mah, cycles = struct.unpack_from(
        "<iiBBiiH", data, 0
    )
    temps = list(data[20:26])  # T1..T4, Ambient, MOS (°C)
    return {
        "voltage_v": round(voltage_mv / 1000.0, 3),
        "current_a": round(current_ma / 1000.0, 3),
        "power_w": round((voltage_mv / 1000.0) * (current_ma / 1000.0), 2),
        "soc_pct": soc,
        "soh_pct": soh,
        "remaining_ah": round(rem_mah / 1000.0, 2),
        "full_capacity_ah": round(full_mah / 1000.0, 2),
        "cycles": cycles,
        "temps_c": temps,
    }


def decode_0x22(data: bytes) -> list[float]:
    """Decode 0x22 Cell Voltages payload (uint16 LE mV per cell)."""
    # First byte may be cell count on some firmware, or straight uint16 LE array
    if len(data) % 2 == 1:
        count = data[0]
        raw_cells = data[1 : 1 + count * 2]
    else:
        raw_cells = data
    cells = []
    for i in range(0, len(raw_cells), 2):
        mv = struct.unpack_from("<H", raw_cells, i)[0]
        if 1000 < mv < 5000:
            cells.append(round(mv / 1000.0, 3))
    return cells


async def send_command(client: BleakClient, rx_buf: bytearray, rx_event: asyncio.Event, cmd: int, wait_reply: bool = True) -> bytes:
    rx_buf.clear()
    rx_event.clear()
    frame = build_frame(cmd)
    await client.write_gatt_char(WRITE_UUID, frame)
    if not wait_reply:
        await asyncio.sleep(0.25)
        return bytes(rx_buf)
    try:
        await asyncio.wait_for(rx_event.wait(), timeout=3.0)
    except asyncio.TimeoutError:
        pass
    return bytes(rx_buf)


async def poll_battery(battery: dict):
    addr = battery["address"]
    rx_buf = bytearray()
    rx_event = asyncio.Event()

    def on_notify(_, data: bytearray):
        if not rx_buf and data.startswith(b"\xaa"):
            rx_buf.extend(data)
        elif rx_buf:
            rx_buf.extend(data)
        if len(rx_buf) >= 3:
            expected_len = rx_buf[2] + 5
            if len(rx_buf) >= expected_len:
                rx_event.set()

    async with BleakClient(addr, timeout=15.0) as client:
        await client.start_notify(NOTIFY_UUID, on_notify)
        await asyncio.sleep(0.2)

        # 1. Handshake (0x00)
        await send_command(client, rx_buf, rx_event, 0x00, wait_reply=False)

        # 2. Main battery metrics (0x21)
        raw_21 = await send_command(client, rx_buf, rx_event, 0x21)

        # 3. Individual cell voltages (0x22)
        raw_22 = await send_command(client, rx_buf, rx_event, 0x22)

        await client.stop_notify(NOTIFY_UUID)

    print(f"\n=== {battery['alias']} ({addr}) ===")
    if raw_21:
        _, payload_21 = parse_frame(raw_21)
        for k, v in decode_0x21(payload_21).items():
            print(f"  {k}: {v}")
    else:
        print("  0x21: No response")

    if raw_22:
        _, payload_22 = parse_frame(raw_22)
        print(f"  cells_v: {decode_0x22(payload_22)}")
    else:
        print("  0x22: No response")


async def main():
    if not CONFIG_FILE.exists():
        print("batteries.json not found.")
        return
    batteries = json.loads(CONFIG_FILE.read_text())
    for bat in batteries:
        try:
            await poll_battery(bat)
        except Exception as e:
            print(f"Error polling {bat['alias']}: {e}")


if __name__ == "__main__":
    asyncio.run(main())
