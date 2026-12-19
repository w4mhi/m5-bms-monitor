import asyncio
import json
import struct
from pathlib import Path
from bleak import BleakScanner, BleakClient

CONFIG_FILE = Path("batteries.json")

WRITE_UUID = "00000002-0000-1000-8000-00805f9b34fb"
NOTIFY_UUID = "00000003-0000-1000-8000-00805f9b34fb"


def load_batteries() -> list[dict]:
    if CONFIG_FILE.exists():
        return json.loads(CONFIG_FILE.read_text())
    return []


def save_batteries(batteries: list[dict]) -> None:
    CONFIG_FILE.write_text(json.dumps(batteries, indent=2))


def build_frame(cmd: int, data: bytes = b"") -> bytes:
    body = bytes([cmd, len(data)]) + data
    cs = sum(body) & 0xFFFF
    return bytes([0xAA]) + body + cs.to_bytes(2, "little")


async def scan_and_add(eco_only: bool = True):
    while True:
        mode_label = "Eco-Worthy / BMS devices" if eco_only else "ALL BLE devices"
        print(f"\nScanning for {mode_label} (6 seconds)...")
        devices = await BleakScanner.discover(timeout=6.0, return_adv=True)

        saved = load_batteries()
        saved_map = {b["address"].upper(): b["alias"] for b in saved}

        candidates = []
        for dev, adv in devices.values():
            name = (dev.name or adv.local_name or "").strip()
            uuids = [u.lower() for u in (adv.service_uuids or [])]
            is_eco = (
                name.upper().startswith(("ECO", "DCH", "BMS"))
                or any(u.startswith("00000001-") for u in uuids)
            )
            if eco_only and not is_eco:
                continue
            candidates.append((is_eco, dev, adv, name or "<Unknown>"))

        # Sort: Eco-Worthy devices first, then strongest RSSI
        candidates.sort(
            key=lambda item: (
                item[0],
                item[2].rssi if item[2].rssi is not None else -999,
            ),
            reverse=True,
        )

        if not candidates:
            print(f"No {mode_label} found.")
            if eco_only:
                swap = input("Scan ALL nearby BLE devices instead? [y/N]: ").strip().lower()
                if swap == "y":
                    eco_only = False
                    continue
            return

        print("\nDiscovered Devices:")
        for idx, (is_eco, dev, adv, name) in enumerate(candidates, start=1):
            tag = "[ECO]" if is_eco else "     "
            status = f" (Saved as '{saved_map[dev.address.upper()]}')" if dev.address.upper() in saved_map else ""
            print(f"  [{idx}] {tag} {name:<20} | {dev.address} | {adv.rssi:>4} dBm{status}")

        print("\nOptions: enter number(s) to add (e.g. 1 or 1,2), 'r' to rescan, 'a' to toggle all/eco filter, or Enter to return:")
        choice = input("> ").strip().lower()

        if not choice:
            return
        if choice == "r":
            continue
        if choice == "a":
            eco_only = not eco_only
            continue

        added_any = False
        for part in choice.split(","):
            part = part.strip()
            if not part.isdigit():
                continue
            idx = int(part) - 1
            if 0 <= idx < len(candidates):
                _, dev, _, name = candidates[idx]
                addr_upper = dev.address.upper()
                if addr_upper in saved_map:
                    print(f"Already saved: {dev.address} ({saved_map[addr_upper]})")
                    continue
                default_alias = name if name != "<Unknown>" else "Eco-Worthy"
                alias = input(f"Label for {dev.address} [{default_alias}]: ").strip() or default_alias
                saved.append({"alias": alias, "address": dev.address})
                saved_map[addr_upper] = alias
                added_any = True
                print(f"Added '{alias}' ({dev.address})")

        if added_any:
            save_batteries(saved)
        return


async def quick_read_ecoworthy(battery: dict):
    """Test live 0x21 + 0x22 readout on an Eco-Worthy pack."""
    addr = battery["address"]
    rx_buf = bytearray()
    rx_event = asyncio.Event()

    def on_notify(_, data: bytearray):
        if not rx_buf and data.startswith(b"\xaa"):
            rx_buf.extend(data)
        elif rx_buf:
            rx_buf.extend(data)
        if len(rx_buf) >= 3 and len(rx_buf) >= rx_buf[2] + 5:
            rx_event.set()

    async def send_cmd(client: BleakClient, cmd: int, wait_reply: bool = True) -> bytes:
        rx_buf.clear()
        rx_event.clear()
        await client.write_gatt_char(WRITE_UUID, build_frame(cmd))
        if not wait_reply:
            await asyncio.sleep(0.25)
            return bytes(rx_buf)
        try:
            await asyncio.wait_for(rx_event.wait(), timeout=3.0)
        except asyncio.TimeoutError:
            pass
        return bytes(rx_buf)

    print(f"\nReading live telemetry from {battery['alias']} ({addr})...")
    try:
        async with BleakClient(addr, timeout=15.0) as client:
            await client.start_notify(NOTIFY_UUID, on_notify)
            await asyncio.sleep(0.2)
            await send_cmd(client, 0x00, wait_reply=False)
            raw_21 = await send_cmd(client, 0x21)
            raw_22 = await send_cmd(client, 0x22)
            await client.stop_notify(NOTIFY_UUID)

        if len(raw_21) >= 31:
            p21 = raw_21[3 : 3 + raw_21[2]]
            v_mv, i_ma, soc, soh, rem_mah, full_mah, cycles = struct.unpack_from("<iiBBiiH", p21, 0)
            print(f"  Voltage: {v_mv / 1000:.3f} V | Current: {i_ma / 1000:.3f} A | SOC: {soc}% | SOH: {soh}%")
            print(f"  Remaining: {rem_mah / 1000:.2f} / {full_mah / 1000:.2f} Ah | Cycles: {cycles}")
        else:
            print(f"  Unexpected 0x21 reply: {raw_21.hex(' ')}")

        if len(raw_22) >= 13:
            p22 = raw_22[3 : 3 + raw_22[2]]
            raw_cells = p22[1:] if len(p22) % 2 == 1 else p22
            cells = [round(struct.unpack_from("<H", raw_cells, i)[0] / 1000.0, 3) for i in range(0, len(raw_cells), 2)]
            print(f"  Cells (V): {cells}")
    except Exception as e:
        print(f"Read failed: {e}")


async def interrogate_raw(battery: dict):
    """Low-level GATT service/characteristic inspector."""
    addr = battery["address"]
    print(f"\nInspecting GATT services on {battery['alias']} ({addr})...")
    try:
        async with BleakClient(addr, timeout=15.0) as client:
            for service in client.services:
                print(f"[Service] {service.uuid} ({service.description})")
                for char in service.characteristics:
                    props = ",".join(char.properties)
                    print(f"  └─ [Char] {char.uuid} | props: [{props}]")
    except Exception as e:
        print(f"GATT inspection error: {e}")


def pick_battery(saved: list[dict], prompt: str) -> dict | None:
    if not saved:
        print("\nNo batteries saved yet.")
        return None
    print("\nSaved Batteries:")
    for i, b in enumerate(saved, start=1):
        print(f"  [{i}] {b['alias']} — {b['address']}")
    sel = input(f"{prompt}: ").strip()
    if sel.isdigit() and 1 <= int(sel) <= len(saved):
        return saved[int(sel) - 1]
    return None


async def main_menu():
    while True:
        saved = load_batteries()
        print("\n=== Eco-Worthy BLE Scanner & Manager ===")
        print("1. Scan & add Eco-Worthy batteries")
        print("2. List saved batteries")
        print("3. Read live battery telemetry (0x21 / 0x22)")
        print("4. Inspect raw GATT services")
        print("5. Remove a saved battery")
        print("6. Exit")

        choice = input("Select option: ").strip()

        if choice == "1":
            await scan_and_add(eco_only=True)
        elif choice == "2":
            if not saved:
                print("\nNo batteries saved yet.")
            else:
                print("\nSaved Batteries:")
                for i, b in enumerate(saved, start=1):
                    print(f"  [{i}] {b['alias']} — {b['address']}")
        elif choice == "3":
            bat = pick_battery(saved, "Select battery number to read")
            if bat:
                await quick_read_ecoworthy(bat)
        elif choice == "4":
            bat = pick_battery(saved, "Select battery number to inspect")
            if bat:
                await interrogate_raw(bat)
        elif choice == "5":
            bat = pick_battery(saved, "Select battery number to remove")
            if bat:
                saved = [b for b in saved if b["address"] != bat["address"]]
                save_batteries(saved)
                print(f"Removed {bat['alias']}")
        elif choice == "6":
            break


if __name__ == "__main__":
    asyncio.run(main_menu())
