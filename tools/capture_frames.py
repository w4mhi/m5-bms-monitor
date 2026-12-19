"""Capture raw Eco-Worthy BMS traffic (with notification chunk boundaries) for test fixtures."""
import asyncio
import json
import sys
import time
from pathlib import Path

from bleak import BleakClient, BleakScanner

WRITE_UUID = "00000002-0000-1000-8000-00805f9b34fb"
NOTIFY_UUID = "00000003-0000-1000-8000-00805f9b34fb"
BATTERIES = Path(__file__).resolve().parent / "batteries.json"
OUT = Path(sys.argv[1])


def build_frame(cmd: int, data: bytes = b"") -> bytes:
    body = bytes([cmd, len(data)]) + data
    cs = sum(body) & 0xFFFF
    return bytes([0xAA]) + body + cs.to_bytes(2, "little")


async def capture(bat: dict) -> dict:
    chunks: list[tuple[float, str]] = []
    t0 = time.monotonic()

    def on_notify(_, data: bytearray):
        chunks.append((round(time.monotonic() - t0, 3), bytes(data).hex()))

    result = {"alias": bat["alias"], "exchanges": []}
    async with BleakClient(bat["address"], timeout=20.0) as client:
        result["mtu"] = client.mtu_size
        result["services"] = [
            {"uuid": s.uuid, "chars": [{"uuid": c.uuid, "props": c.properties} for c in s.characteristics]}
            for s in client.services
        ]
        await client.start_notify(NOTIFY_UUID, on_notify)
        await asyncio.sleep(0.3)
        for cmd in (0x00, 0x21, 0x22, 0x21):
            chunks.clear()
            frame = build_frame(cmd)
            await client.write_gatt_char(WRITE_UUID, frame)
            await asyncio.sleep(1.5)
            result["exchanges"].append({"cmd": f"0x{cmd:02x}", "sent": frame.hex(), "chunks": list(chunks)})
        await client.stop_notify(NOTIFY_UUID)
    return result


async def main():
    print("Scanning 8s for advertisement data...")
    devs = await BleakScanner.discover(timeout=8.0, return_adv=True)
    adverts = []
    for dev, adv in devs.values():
        name = (dev.name or adv.local_name or "")
        if name.upper().startswith(("ECO", "DCH", "BMS")) or any(u.lower().startswith("00000001-") for u in adv.service_uuids or []):
            adverts.append({
                "name": name, "address": dev.address, "rssi": adv.rssi,
                "service_uuids": adv.service_uuids,
                "manufacturer_data": {str(k): v.hex() for k, v in (adv.manufacturer_data or {}).items()},
                "service_data": {k: v.hex() for k, v in (adv.service_data or {}).items()},
            })
    print(json.dumps(adverts, indent=2))

    out = {"adverts": adverts, "batteries": []}
    for bat in json.loads(BATTERIES.read_text()):
        print(f"\nCapturing {bat['alias']}...")
        try:
            r = await capture(bat)
            out["batteries"].append(r)
            for ex in r["exchanges"]:
                print(f"  {ex['cmd']} sent={ex['sent']}")
                for t, h in ex["chunks"]:
                    print(f"     +{t}s [{len(h)//2:3d}B] {h}")
        except Exception as e:
            print(f"  FAILED: {e!r}")
            out["batteries"].append({"alias": bat["alias"], "error": repr(e)})
    OUT.write_text(json.dumps(out, indent=2))
    print(f"\nSaved to {OUT}")


asyncio.run(main())
