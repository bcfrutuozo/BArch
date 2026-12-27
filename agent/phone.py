#!/usr/bin/env python3
"""The phone connected to this PC, an iPhone or an Android: BArch Control's System > Phone and `barch phone info`.

    phone.py info       every phone here and each thing it can tell (JSON)
    phone.py bar        the phones for the bar's icons: name, address, level, charging, `ferry`: BlueFerry's iPhone (JSON)
    phone.py sound <address> on|off     opens or closes the Bluetooth sound of a phone that is not BlueFerry's
    phone.py trust      asks the iPhone on the cable to trust this PC (it shows the question)

Nothing is written to the phone and nothing is kept: a phone that leaves takes its numbers with it. Two ways in, joined when they are the same phone:
  * Bluetooth (BlueZ, and BlueFerry for the iPhone): name, model, battery (an Android's in fifths, with signal and operator: phone_player.py). No profile carries the serial, the IMEI or the ICCID;
  * the cable: libimobiledevice for an iPhone that trusts this PC; an Android's file channel (MTP), a Samsung's modem channel, and
    adb for the rest where USB debugging is on and allowed (android-tools).
What is missing says why (`why`), so the page can ask for the cable. adb is only started for a phone that offers it: its
server would stay behind otherwise. `rows()` and everything named *_facts are pure (agent/tests/test_phone.py). Linux only.
"""
from __future__ import annotations

import json
import os
import plistlib
import re
import select
import subprocess
import sys
import termios
import time
from datetime import datetime
from pathlib import Path

CABLE = "You must connect the cable to see this"
TRUST = "Unlock the phone and tap Trust to see this"
DEBUG = "Turn on USB debugging on the phone to see this"
ALLOW = "Unlock the phone and allow USB debugging to see this"
REFUSED = "The phone refused to answer: unlock it and connect the cable again"
TOOL = "Needs android-tools on this PC"
NEVER = "This phone does not tell it"
FILES = "Choose File transfer in the phone's USB notification to see this"
# what neither the cable nor Bluetooth gets out of one: no row for it, unless some model tells it after all
UNTOLD = {"ios": {"signal", "temp"}, "android": {"iccid", "line", "imsi", "wifi"}}

FERRY = Path.home() / ".config/blueferry/settings.json"
LINE = Path(os.environ.get("XDG_RUNTIME_DIR", "/tmp")) / "barch-phone-line.json"      # battery and signal by Bluetooth (phone_player.py)
SOURCE = "0000110a-0000-1000-8000-00805f9b34fb"

# group, key, label, private (masked until asked for)
ROWS = [
    ("Phone", "name", "Name", False), ("Phone", "model", "Model", False), ("Phone", "system", "System version", False),
    ("Phone", "patch", "Security update", False), ("Phone", "number", "Model number", False), ("Phone", "serial", "Serial number", True),
    ("Phone", "passcode", "Passcode", False), ("Phone", "activation", "Activation", False), ("Phone", "language", "Language and region", False),
    ("Phone", "zone", "Time zone", False), ("Phone", "modem", "Modem version", False), ("Phone", "cloud", "iCloud backup", False),
    ("Battery", "battery", "Charge", False), ("Battery", "power", "State", False), ("Battery", "health", "Battery health", False),
    ("Battery", "cycles", "Charge cycles", False), ("Battery", "charger", "Charger", False), ("Battery", "voltage", "Voltage", False),
    ("Battery", "current", "Current", False), ("Battery", "temp", "Temperature", False),
    ("Line", "operator", "Operator", False), ("Line", "signal", "Signal", False), ("Line", "sim", "SIM", False),
    ("Line", "line", "Phone number", True), ("Line", "iccid", "ICCID", True), ("Line", "iccid2", "ICCID 2", True),
    ("Line", "imei", "IMEI", True), ("Line", "imei2", "IMEI 2", True), ("Line", "imsi", "IMSI", True),
    ("Storage", "used", "Used", False), ("Storage", "free", "Free", False), ("Storage", "total", "Capacity", False), ("Storage", "photos", "Photos and videos", False),
    ("Network", "wifi", "Wi-Fi address", True), ("Network", "bt", "Bluetooth address", True),
]
OPTIONAL = {"patch", "iccid2", "imei2", "number", "charger", "photos", "cloud", "activation", "passcode", "modem"}       # a row only when there is something in it

IPHONES = {
    "iPhone11,2": "XS", "iPhone11,4": "XS Max", "iPhone11,6": "XS Max", "iPhone11,8": "XR", "iPhone12,1": "11",
    "iPhone12,3": "11 Pro", "iPhone12,5": "11 Pro Max", "iPhone12,8": "SE (2nd generation)", "iPhone13,1": "12 mini",
    "iPhone13,2": "12", "iPhone13,3": "12 Pro", "iPhone13,4": "12 Pro Max", "iPhone14,2": "13 Pro", "iPhone14,3": "13 Pro Max",
    "iPhone14,4": "13 mini", "iPhone14,5": "13", "iPhone14,6": "SE (3rd generation)", "iPhone14,7": "14", "iPhone14,8": "14 Plus",
    "iPhone15,2": "14 Pro", "iPhone15,3": "14 Pro Max", "iPhone15,4": "15", "iPhone15,5": "15 Plus", "iPhone16,1": "15 Pro",
    "iPhone16,2": "15 Pro Max", "iPhone17,1": "16 Pro", "iPhone17,2": "16 Pro Max", "iPhone17,3": "16", "iPhone17,4": "16 Plus",
    "iPhone17,5": "16e", "iPhone18,1": "17 Pro", "iPhone18,2": "17 Pro Max", "iPhone18,3": "17", "iPhone18,4": "Air",
}
# Brazil's; another country's shows its code
OPERATORS = {"72402": "TIM", "72403": "TIM", "72404": "TIM", "72408": "TIM", "72405": "Claro", "72438": "Claro",
             "72406": "Vivo", "72410": "Vivo", "72411": "Vivo", "72423": "Vivo", "72416": "Oi", "72431": "Oi", "72432": "Algar",
             "72433": "Algar", "72434": "Algar", "72415": "Sercomtel"}


def run(cmd, timeout=8, raw=False):
    """What it wrote, or None when it failed."""
    try:
        r = subprocess.run(cmd, capture_output=True, timeout=timeout)
    except (OSError, subprocess.TimeoutExpired):
        return None
    if r.returncode:
        return None
    return r.stdout if raw else r.stdout.decode(errors="replace")


def size(n):
    return f"{n / 1e12:.2f} TB" if n >= 1e12 else f"{n / 1e9:.1f} GB"


def number(text):
    m = re.search(r"-?\d+", str(text or ""))
    return int(m.group()) if m else None


def storage(total, free):
    if not total or free is None or not 0 <= free <= total:
        return {}
    used = total - free
    return {"used": size(used), "free": size(free), "total": size(total), "used_part": round(used / total, 3)}


# ---------------------------------------------------------------- iPhone, on the cable

def ios_name(product):
    return f"iPhone {IPHONES[product]} ({product})" if product in IPHONES else product or None


def ios_facts(main, disk=None, power=None, gauge=None, more=None):
    """From lockdown's own keys, its disk and battery domains, the battery's registry entry, and `more`: the other domains in one."""
    disk, power, gauge, more = disk or {}, power or {}, gauge or {}, more or {}
    mcc, mnc = (str(main.get(k) or "") for k in ("MobileSubscriberCountryCode", "MobileSubscriberNetworkCode"))
    code = f"{mcc}{mnc.zfill(2)}" if mcc and mnc else ""
    level = power.get("BatteryCurrentCapacity")
    f = {
        "name": main.get("DeviceName"), "model": ios_name(main.get("ProductType")),
        "system": f"iOS {main['ProductVersion']} ({main.get('BuildVersion', '?')})" if main.get("ProductVersion") else None,
        "number": f"{main['ModelNumber']}{main.get('RegionInfo', '')}" if main.get("ModelNumber") else None,
        "serial": main.get("SerialNumber"),
        "operator": OPERATORS.get(code) or (f"{mcc}-{mnc}" if code else None),
        "sim": {"kCTSIMSupportSIMStatusReady": "Ready", "kCTSIMSupportSIMStatusNotInserted": "None",
                "kCTSIMSupportSIMStatusPINLocked": "Locked by its PIN"}.get(main.get("SIMStatus") or ""),
        "line": main.get("PhoneNumber"), "iccid": main.get("IntegratedCircuitCardIdentity"),
        "iccid2": main.get("IntegratedCircuitCardIdentity2"), "imei": main.get("InternationalMobileEquipmentIdentity"),
        "passcode": {True: "Set", False: "Not set"}.get(main.get("PasswordProtected")), "zone": main.get("TimeZone"),
        "activation": main.get("ActivationState"), "modem": main.get("BasebandVersion"), "imsi": main.get("InternationalMobileSubscriberIdentity"),
        "language": " · ".join(str(more[k]) for k in ("Language", "Locale") if more.get(k)), "cloud": cloud(more),
        "photos": size(more["PhotoUsage"]) if number(more.get("PhotoUsage")) else None,
        "imei2": main.get("InternationalMobileEquipmentIdentity2"), "wifi": main.get("WiFiAddress"), "bt": main.get("BluetoothAddress"),
    }
    if isinstance(level, int):
        f["level"] = level
        f["power"] = "Full" if power.get("FullyCharged") else "Charging" if power.get("BatteryIsCharging") else "On the cable, not charging"
    if f["sim"] == "Ready" and main.get("SIM1IsEmbedded") is not None:
        f["sim"] = "Ready, eSIM" if main["SIM1IsEmbedded"] else "Ready, a card"
    f |= storage(disk.get("TotalDiskCapacity"), disk.get("TotalDataAvailable"))
    gauge = {**(gauge.get("BatteryData") or {}), **gauge}       # one level down since some iOS
    design, most = gauge.get("DesignCapacity"), gauge.get("NominalChargeCapacity") or gauge.get("AppleRawMaxCapacity")
    if design and most:
        f["health"] = f"{min(100, round(100 * most / design))}% ({most} of {design} mAh)"
    if isinstance(gauge.get("CycleCount"), int):
        f["cycles"] = str(gauge["CycleCount"])
    volts, plug = gauge.get("Voltage"), gauge.get("AdapterDetails") or {}
    if isinstance(volts, int):
        f["voltage"] = f"{volts / 1000:.2f} V"
    if isinstance(gauge.get("InstantAmperage"), int):
        # a negative one may come as what 64 bits make of it
        ma = gauge["InstantAmperage"]
        ma = ma - (1 << 64) if ma >= 1 << 63 else ma
        f["current"] = f"{abs(ma)} mA {'in' if ma >= 0 else 'out'}"
    if gauge.get("ExternalConnected") and plug.get("Watts"):
        f["charger"] = f"{plug['Watts']} W" + (f" ({plug['AdapterVoltage'] / 1000:g} V, {plug['Current'] / 1000:g} A)"
                                               if plug.get("AdapterVoltage") and plug.get("Current") else "") + (", wireless" if plug.get("IsWireless") else "")
    if isinstance(gauge.get("Temperature"), int):
        f["temp"] = f"{gauge['Temperature'] / 100:.1f} °C"
    return clean(f)


def cloud(more):
    """Apple counts its seconds from 2001."""
    on = more.get("CloudBackupEnabled")
    if on is None:
        return None
    last = number(more.get("LastCloudBackupDate"))
    when = f", last {datetime.fromtimestamp(last + 978307200):%d %b %Y, %H:%M}" if last else ""
    return ("On" if on in (True, "True", "true", 1) else "Off") + when


def clean(f):
    return {k: v for k, v in f.items() if v not in (None, "")}


def plist(cmd):
    try:
        d = plistlib.loads(run(cmd, raw=True) or b"")
        return d if isinstance(d, dict) else {}
    except Exception:  # noqa: BLE001 - an answer that is not a plist is no answer
        return {}


def ios_cable():
    out = []
    for udid in (run(["idevice_id", "-l"]) or "").split():
        # validated first: asking anything else of a phone that does not trust this PC makes it ask, again and again
        if run(["idevicepair", "-u", udid, "validate"]) is None:
            out.append({"os": "ios", "cable": True, "state": "trust", "facts": {"name": "iPhone"}})
            continue
        info = ["ideviceinfo", "-u", udid, "-x"]
        gauge = plist(["idevicediagnostics", "-u", udid, "ioregentry", "AppleSmartBattery"])
        out.append({"os": "ios", "cable": True, "state": "read", "facts": ios_facts(
            plist(info), plist([*info, "-q", "com.apple.disk_usage"]), plist([*info, "-q", "com.apple.mobile.battery"]),
            gauge.get("IORegistry") or gauge,
            {k: v for q in ("international", "mobile.backup", "disk_usage.factory") for k, v in plist([*info, "-q", f"com.apple.{q}"]).items()})})
    return out


# ---------------------------------------------------------------- Android, on the cable

def props(text):
    return dict(re.findall(r"^\[([^\]]+)\]: \[(.*)\]\r?$", text or "", re.M))


def dump(text):
    """`dumpsys battery`: "  level: 80" lines, the first of each name."""
    out = {}
    for k, v in re.findall(r"^\s+([\w ]+?): *(.*?)\s*$", text or "", re.M):
        out.setdefault(k.lower(), v)
    return out


def android_facts(getprop, battery="", df="", radio="", sims="", full=None, design=None, cycles=None):
    p, b = props(getprop), dump(battery)
    maker, model = p.get("ro.product.manufacturer", ""), p.get("ro.product.model", "")
    title = p.get("ro.product.marketname") or p.get("ro.config.marketing_name") or model
    if maker and not title.lower().startswith(maker.lower()):
        title = f"{maker[:1].upper()}{maker[1:]} {title}"
    f = {
        "name": p.get("persist.sys.device_name") or p.get("net.hostname") or title,
        "model": title + (f" ({model})" if model and model not in title else ""),
        "system": f"Android {p['ro.build.version.release']}" if p.get("ro.build.version.release") else None,
        "patch": p.get("ro.build.version.security_patch"), "serial": p.get("ro.serialno") or p.get("ro.boot.serialno"),
        "operator": " / ".join(dict.fromkeys(x for x in p.get("gsm.operator.alpha", "").split(",") if x)),
        "sim": " / ".join(dict.fromkeys({"LOADED": "Ready", "READY": "Ready", "ABSENT": "None", "PIN_REQUIRED": "Locked by its PIN"}.get(x, x.capitalize())
                                        for x in p.get("gsm.sim.state", "").split(",") if x)),
    }
    f |= {"language": p.get("persist.sys.locale") or p.get("ro.product.locale"), "zone": p.get("persist.sys.timezone")}
    volts, amps = number(b.get("voltage")), number(b.get("current now"))
    f["voltage"] = f"{volts / 1000:.2f} V" if volts else None
    f["current"] = f"{abs(amps) // 1000} mA {'in' if amps >= 0 else 'out'}" if amps else None           # Samsung's, in microamperes
    level, scale = number(b.get("level")), number(b.get("scale")) or 100
    if level is not None:
        f["level"] = round(100 * level / scale)
        f["power"] = {2: "Charging", 3: "On battery", 4: "On the cable, not charging", 5: "Full"}.get(number(b.get("status")))
        t = number(b.get("temperature"))
        f["temp"] = f"{t / 10:.1f} °C" if t else None
    # microampere-hours in the kernel, a percentage from Samsung, a word from everyone
    full, design = number(full), number(design)
    samsung = number(b.get("msavedbatteryasoc"))
    word = {2: "Good", 3: "Overheated", 4: "Dead", 5: "Over voltage", 6: "Failing", 7: "Cold"}.get(number(b.get("health")))
    if full and design and full > 0 and design > 0:
        f["health"] = f"{min(100, round(100 * full / design))}% ({full // 1000} of {design // 1000} mAh)"
    elif samsung and 0 < samsung <= 100:
        f["health"] = f"{samsung}%"
    else:
        f["health"] = word
    logged = re.findall(r"\bcycle_count:(\d+)", battery)           # Samsung's own log, the last being now
    n = number(cycles) or number(b.get("cycle count")) or (int(logged[-1]) if logged else None)
    f["cycles"] = str(n) if n and n > 0 else None
    m = re.search(r"^\S+\s+(\d+)\s+(\d+)\s+(\d+)\s+\d+%", df or "", re.M)
    if m:
        f |= storage(int(m[1]) * 1024, int(m[3]) * 1024)
    # 0 to 4 of the network in use; dBm beside it when it is there. 2147483647 is "unknown"
    s = re.search(r"mSignalStrength=.*", radio or "")
    if s:
        levels = [int(x) for x in re.findall(r"\blevel ?= ?([0-4])\b", s[0])]
        dbm = [int(x) for x in re.findall(r"\b(?:rsrp|ssRsrp|rssi|rscp) ?= ?(-\d{2,3})\b", s[0])]
        if levels:
            f["signal"] = f"{max(levels)} of 4" + (f" ({max(dbm)} dBm)" if dbm else "")
            f["signal_part"] = max(levels) / 4
    rows = [dict(re.findall(r"(\w+)=([^,\n]*)", r)) for r in (sims or "").splitlines() if r.startswith("Row:")]
    # a card that is out keeps its row, with no slot
    rows = [r for r in rows if r.get("sim_id", "0").strip() != "-1"]
    for key, column in (("iccid", "icc_id"), ("line", "number")):
        got = [r[column].strip() for r in rows if re.fullmatch(r"\+?[0-9A-Fa-f]{8,22}", r.get(column, "").strip())]
        if got:
            f[key] = got[0]
            if key == "iccid" and len(got) > 1:
                f["iccid2"] = got[1]
    return clean(f)


def usb_name(maker, product):
    product = product.replace("_", " ").strip()
    return product if product.lower().startswith(maker.strip().lower()) and product else f"{maker} {product}".strip() or "Android"


def modem_facts(text):
    """A Samsung's answer to AT+DEVCONINFO: what it tells any PC on the cable, with no USB debugging."""
    o = dict(re.findall(r"\b([A-Z]+)\(([^)]*)\)", text))
    f = {"model": f"Samsung {o['MN']}" if o.get("MN") else None, "serial": o.get("SN"), "line": o.get("PN"),
         # its MCC and MNC are the nearest network's, there with no SIM too: not said
         "system": f"Firmware {o['VER'].split('/')[0]}" if o.get("VER") else None}
    imei = [n for n in o.get("IMEI", "").split(",") if re.fullmatch(r"\d{14,17}", n)]
    return clean(f | dict(zip(("imei", "imei2"), imei)))


def files_facts(text):
    """mtp-detect's report: the battery to the unit, and the storage once the phone is set to transfer files."""
    def one(pattern):
        m = re.search(pattern, text)
        return m[1].strip() if m else None
    f = {"name": one(r"Friendly name: (.+)"), "model": " ".join(x for x in ((one(r"Manufacturer: (.+)") or "").capitalize(), one(r"\bModel: (.+)")) if x),
         "serial": one(r"Serial number: (.+)")}
    m = re.search(r"Battery level (\d+) of (\d+)", text)
    if m and int(m[2]):
        f["level"] = round(100 * int(m[1]) / int(m[2]))
    total, free = one(r"MaxCapacity: (\d+)"), one(r"FreeSpaceInBytes: (\d+)")
    if total and free and int(total):
        f |= storage(int(total), int(free))
    return clean(f)


def modem(port):
    """One question to a Samsung's modem channel; it only reads."""
    try:
        fd = os.open(port, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
    except OSError:
        return ""
    got = b""
    try:
        a = termios.tcgetattr(fd)
        a[0] = a[1] = a[3] = 0
        a[2] = termios.CS8 | termios.CREAD | termios.CLOCAL
        termios.tcsetattr(fd, termios.TCSANOW, a)
        os.write(fd, b"AT+DEVCONINFO\r\n")
        end = time.monotonic() + 5
        while time.monotonic() < end and not re.search(rb"DEVCONINFO: .*OK\r\n", got, re.S):
            if select.select([fd], [], [], 0.3)[0]:
                got += os.read(fd, 4096)
    except (OSError, termios.error):
        pass
    finally:
        os.close(fd)
    return got.decode(errors="replace")


def usb_androids(root="/sys/bus/usb/devices"):
    """The phones on the USB ports that are not Apple's: { name, serial, adb } by the interfaces they offer."""
    out = []
    for d in sorted(Path(root).glob("*")):
        if ":" in d.name:
            continue

        def get(name, at=d):
            try:
                return (at / name).read_text().strip()
            except OSError:
                return ""
        if not get("idVendor") or get("idVendor") == "05ac":
            continue
        faces = [(get("bInterfaceClass", i) + get("bInterfaceSubClass", i) + get("bInterfaceProtocol", i), get("interface", i))
                 for i in d.glob(f"{d.name}:*")]
        adb = any(c == "ff4201" for c, _ in faces)
        # file transfer: a phone, or a camera and a player, which do not name their interface MTP
        if adb or any(name == "MTP" for _, name in faces):
            out.append({"name": usb_name(get("manufacturer"), get("product")), "serial": get("serial"), "adb": adb,
                        "modem": next((f"/dev/{t.name}" for t in d.glob(f"{d.name}:*/tty/ttyACM*") if get("idVendor") == "04e8"), "")})
    return out


def android_cable(brief=False):
    out = []
    phones = usb_androids()
    listed = {}
    have = bool(run(["sh", "-c", "command -v adb"]))
    if have and any(p["adb"] for p in phones):
        listed = dict(re.findall(r"^(\S+)\s+(device|unauthorized|offline)\b", run(["adb", "devices"], 15) or "", re.M))
    for p in phones:
        state = "debug" if not p["adb"] else "tool" if not have else "read" if listed.get(p["serial"]) == "device" else "allow"
        got = {"os": "android", "cable": True, "state": state, "facts": clean({"name": p["name"], "serial": p["serial"]})}
        out.append(got)
        if state != "read":
            if not brief:       # what it tells without USB debugging
                files = files_facts(run(["mtp-detect"], 12) or "") if len(phones) == 1 else {}
                got["facts"] |= files | (modem_facts(modem(p["modem"])) if p["modem"] else {})
                got["storage"] = "total" in files
            continue

        def sh(cmd, at=p["serial"]):
            return run(["adb", "-s", at, "shell", cmd]) or ""
        # allowed, and yet it closes every command: still being set up, locked since it started, or Samsung's Auto Blocker
        known = sh("getprop")
        if not known.strip():
            got["state"] = "refused"
            continue
        name = sh("settings get global device_name").strip()
        name = {"name": name} if name and name != "null" else {}
        if brief:
            got["facts"] |= android_facts(known, sh("dumpsys battery")) | name
            continue
        power = "/sys/class/power_supply/battery/"
        got["facts"] |= android_facts(
            known, sh("dumpsys battery"), sh("df -k /data"), sh("dumpsys telephony.registry"),
            sh("content query --uri content://telephony/siminfo --projection sim_id:icc_id:number"),
            *(sh(f"cat {power}{x} 2>/dev/null") for x in ("charge_full", "charge_full_design", "cycle_count")))
        got["facts"] |= name
        # a Samsung's serial and IMEI, which Android no longer gives a debugger
        got["facts"] |= {k: v for k, v in (modem_facts(modem(p["modem"])) if p["modem"] else {}).items() if k in ("imei", "imei2", "line") or k not in got["facts"]}
    return out


# ---------------------------------------------------------------- Bluetooth

def bluez_phones(objects):
    """The connected phones of BlueZ's GetManagedObjects, with the path of what tells their model."""
    out = []
    for path, faces in objects.items():
        d = {k: v.get("data") for k, v in (faces.get("org.bluez.Device1") or {}).items()}
        if not d.get("Connected") or d.get("Icon") != "phone":
            continue
        chars = {str(f["org.bluez.GattCharacteristic1"]["UUID"]["data"])[:8]: (p, f["org.bluez.GattCharacteristic1"])
                 for p, f in objects.items() if p.startswith(path + "/") and "org.bluez.GattCharacteristic1" in f}
        ask, face = chars.get("00002a24", (None, {}))
        known = bytes((face.get("Value") or {}).get("data") or [])
        apple = "v004C" in (d.get("Modalias") or "")
        facts = {"name": d.get("Alias") or d.get("Name"), "bt": d.get("Address"),
                 "level": ((faces.get("org.bluez.Battery1") or {}).get("Percentage") or {}).get("data")}
        out.append({"os": "ios" if apple else "android", "bluetooth": True, "model_at": ask,
                    # a way open for its sound (what this PC sends to a headset is none of a phone's)
                    "sound": any(p.startswith(path + "/") and "org.bluez.MediaTransport1" in x for p, x in objects.items()),
                    "facts": clean(facts),
                    "product": known.decode(errors="replace").strip("\0 ")})
    return out


def line_facts(o):
    """What an Android tells a hands-free set, in steps of five: battery, signal, operator."""
    f = {"operator": o.get("operator")}
    if "battery" in o:
        f |= {"level": max(5, 20 * o["battery"]), "about": True}
    if o.get("service") == 0:
        f |= {"signal": "No network", "operator": "No network"}
    elif "signal" in o:
        f |= {"signal": f"{o['signal']} of 5", "signal_part": o["signal"] / 5}
    return clean(f)


def maker(info):
    """Whose phone `bluetoothctl info` shows: "apple", "other", or "" when it does not tell (an iPhone not paired yet)."""
    ids = re.findall(r"Modalias: bluetooth:v([0-9A-F]{4})", info, re.I) or re.findall(r"ManufacturerData(?:\.| )Key: 0x([0-9a-f]{4})", info, re.I)
    return "" if not ids else "apple" if ids[0].upper() == "004C" else "other"


def busctl(*args):
    try:
        return json.loads(run(["busctl", "--json=short", "--timeout=5", *args]) or "")["data"][0]
    except (ValueError, KeyError, IndexError, TypeError):
        return None


def bluetooth():
    phones = bluez_phones(busctl("--system", "call", "org.bluez", "/", "org.freedesktop.DBus.ObjectManager", "GetManagedObjects") or {})
    for p in phones:
        at = p.pop("model_at")
        product = p.pop("product")
        if at and not product:
            got = busctl("--system", "call", "org.bluez", at, "org.bluez.GattCharacteristic1", "ReadValue", "a{sv}", "0")
            product = bytes(got or []).decode(errors="replace").strip("\0 ")
        if product:
            p["facts"]["model"] = ios_name(product) if p["os"] == "ios" else product
        if p["os"] == "android":
            try:
                p["facts"] |= line_facts(json.loads(LINE.read_text())[p["facts"]["bt"]])
            except (OSError, ValueError, KeyError, TypeError):
                pass
        if p["os"] == "ios":
            try:
                ferry = json.loads(busctl("--user", "--auto-start=no", "call", "io.weirdware.BlueFerry", "/io/weirdware/BlueFerry",
                                          "io.weirdware.BlueFerry.Messages1", "GetStatus") or "{}")
            except ValueError:
                ferry = {}
            p["facts"] |= ferry_facts(ferry)
    return phones


def ferry_address():
    """The iPhone BlueFerry looks after."""
    try:
        return json.loads(FERRY.read_text())["verified_iphone_setup"]["device"].upper()
    except (OSError, ValueError, KeyError, TypeError, AttributeError):
        return ""


def bar(phones, ferry):
    """What the bar's icons need, a phone each: BlueFerry's first, the others by name."""
    out = []
    for p in phones:
        f = p["facts"]
        at = f.get("bt", "").upper() if p["bluetooth"] else ""
        out.append({"id": at or f.get("serial") or f.get("name", "Phone"), "name": f.get("name") or "Phone", "os": p["os"], "address": at,
                    "cable": p["cable"], "bluetooth": p["bluetooth"], "level": f.get("level", -1), "about": bool(f.get("about")), "sound": bool(p.get("sound")),
                    "charging": f.get("power") in ("Charging", "Full"), "ferry": bool(at) and at == ferry and p["os"] == "ios"})
    return sorted(out, key=lambda p: (not p["ferry"], p["name"].lower()))


def sound(address, on):
    """A phone's music on this PC, or back on the phone. An Android opens its sound here by itself, again right after it is closed,
    so while it is not asked for the phone is not `Trusted`: BlueZ refuses what it opens. The phone's remote control falls with the sound
    (BlueZ's policy), and phone_player.py keeps the phone connected. An Android pauses when its sound leaves, as with a headphone
    taken out, and obeys no "play" from here without it: it goes on by a tap on the phone."""
    if not re.fullmatch(r"(?:[0-9A-F]{2}:){5}[0-9A-F]{2}", address):
        return False
    objects = busctl("--system", "call", "org.bluez", "/", "org.freedesktop.DBus.ObjectManager", "GetManagedObjects") or {}
    path = next((p for p, f in objects.items() if (f.get("org.bluez.Device1", {}).get("Address") or {}).get("data") == address), None)
    if not path:
        return False

    def ask(face, method, *args, wait=15, at=path):
        return run(["busctl", "--system", f"--timeout={wait}", "call", "org.bluez", at, face, method, *args], wait + 5) is not None

    def player():
        got = busctl("--system", "call", "org.bluez", "/", "org.freedesktop.DBus.ObjectManager", "GetManagedObjects") or {}
        return next(((p, (f["org.bluez.MediaPlayer1"].get("Status") or {}).get("data")) for p, f in got.items()
                     if p.startswith(path + "/") and "org.bluez.MediaPlayer1" in f), ("", ""))

    run(["busctl", "--system", "set-property", "org.bluez", path, "org.bluez.Device1", "Trusted", "b", "true" if on else "false"])
    if on:
        if not ask("org.bluez.Device1", "ConnectProfile", "s", SOURCE):
            return False
        for _ in range(8):      # asked for here: it plays
            at, status = player()
            if status == "playing" or (at and ask("org.bluez.MediaPlayer1", "Play", wait=2, at=at)):
                break
            time.sleep(0.4)
        return True
    ways = any(p.startswith(path + "/") and "org.bluez.MediaTransport1" in f for p, f in objects.items())
    return not ways or ask("org.bluez.Device1", "DisconnectProfile", "s", SOURCE)


def ferry_facts(d):
    f = {"level": d.get("phone_battery_level"), "operator": d.get("phone_network_name")}
    s = d.get("phone_signal_strength")
    if isinstance(s, int):
        f |= {"signal": f"{s}%", "signal_part": s / 100}
    return clean(f)


# ---------------------------------------------------------------- together

def join(cable, air):
    """One entry a phone: on both ways it is the same one by its Bluetooth address, or being the only two of their kind."""
    air = list(air)
    out = []
    for c in cable:
        mac = c["facts"].get("bt", "").lower()
        alike = [a for a in air if a["os"] == c["os"]]
        same = next((a for a in alike if mac and a["facts"].get("bt", "").lower() == mac), None)
        if not same and not mac and len(alike) == 1 and sum(x["os"] == c["os"] for x in cable) == 1:
            same = alike[0]
        if same:
            air.remove(same)
            facts = dict(same["facts"])
            if c["state"] != "read":            # the cable tells only a name yet: the phone's own is better
                facts = {**c["facts"], **facts}
                if "level" in c["facts"]:           # to the unit
                    facts["level"] = c["facts"]["level"]
                    facts.pop("about", None)
            else:
                if "level" in c["facts"]:           # to the unit
                    facts.pop("about", None)
                facts |= c["facts"]
            c = {**c, "bluetooth": True, "facts": facts}
        out.append(c)
    return [{"cable": False, "bluetooth": False, "state": "none", **p} for p in out + air]


def why(phone, key):
    if key in ("used", "free", "total") and phone.get("storage") is False and phone["cable"]:
        return FILES
    return {"none": CABLE, "trust": TRUST, "debug": DEBUG, "allow": ALLOW, "refused": REFUSED, "tool": TOOL}.get(phone["state"], NEVER)


def rows(phone):
    f = dict(phone["facts"])
    if "level" in f:
        f["battery"] = ("About " if f.get("about") else "") + f"{f['level']}%"
    part = {"battery": f["level"] / 100 if "level" in f else None, "used": f.get("used_part"), "signal": f.get("signal_part")}
    out = []
    for group, key, label, private in ROWS:
        value = f.get(key)
        if value is None and (key in OPTIONAL or key in UNTOLD[phone["os"]] or why(phone, key) == NEVER):
            continue
        out.append({"group": group, "key": key, "label": label, "private": private, "value": value,
                    "why": None if value is not None else why(phone, key), "part": part.get(key)})
    return out


def main(argv):
    what = argv[0] if argv else ""
    if what == "info":
        phones = join(ios_cable() + android_cable(), bluetooth())
        print(json.dumps({"ok": True, "phones": [
            {"os": p["os"], "cable": p["cable"], "bluetooth": p["bluetooth"], "state": p["state"],
             "name": p["facts"].get("name") or "Phone", "rows": rows(p)} for p in phones]}, ensure_ascii=False))
    elif what == "bar":
        print(json.dumps({"ok": True, "phones": bar(join(android_cable(brief=True), bluetooth()), ferry_address())}, ensure_ascii=False))
    elif what == "sound" and len(argv) == 3 and argv[2] in ("on", "off"):
        done = sound(argv[1].upper(), argv[2] == "on")
        print(json.dumps({"ok": done}))
        return 0 if done else 1
    elif what == "maker" and len(argv) == 2:
        print(maker(run(["bluetoothctl", "info", argv[1]], 4) or ""))
    elif what == "trust":
        r = subprocess.run(["idevicepair", "pair"], capture_output=True, text=True, timeout=20)
        text = (r.stdout + r.stderr).strip().splitlines()
        print(json.dumps({"ok": r.returncode == 0, "text": text[-1] if text else ""}))
        return r.returncode
    else:
        print(__doc__, file=sys.stderr)
        return 2
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
