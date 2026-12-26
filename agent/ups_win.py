"""agent/ups_win.py: the Ragtech UPS on Windows, for agent/ups.py: NUT's driver does not build there, so this asks the UPS
what that driver asks (drivers/ragtech.c, its "family 10") and answers with the driver's own names.

Read only by construction: what can go to the UPS is READS, the requests written out here byte by byte, all of the read
opcode (0x04). Its other opcodes write, and one of the things they write is the shutdown, from which this UPS does not come
back by itself: never add one. DTR and RTS stay low, since some of these take them as a remote shutdown.
`variables()` and `status()` are pure and covered by agent/tests/test_ups_win.py.
"""
from __future__ import annotations

import sys
import time

MAIN, CALIB = "main", "calib"
READS = {                       # AA, read, address (2), how many, their sum
    MAIN: bytes((0xAA, 0x04, 0x00, 0x80, 30, 0x9E)),
    CALIB: bytes((0xAA, 0x04, 0x00, 0xF3, 1, 0xF4)),
}
VIDPID = "VID_04D8&PID_000A"    # Microchip's generic serial port: what answers must also look like the UPS
VA = (600, 600, 700, 700, 900, 900, 1200, 1200, 1300, 1300, 1400, 1400, 1600, 1600, 1800, 1800, 2000, 2000, 2200, 2200)
AMPS = (3.2, 1.7, 3.2, 2.3, 4.94, 2.64, 6.37, 3.41, 9.56, 5.11, 11.15, 5.96, 12.8, 6.8, 14.4, 7.65, 15.93, 8.52, 17.52, 9.37)


# ---------------------------------------------------------------- pure

def status(st: int, fault: int) -> tuple[str, str]:
    """ups.status and ups.alarm, from the registers 0x90 and 0x91."""
    flags = ["OB" if st & 0x40 else "OL"]
    flags += [name for on, name in ((fault & 0x01, "LB"), (fault & 0x08, "OVER"), (st & 0x04, "CAL"), (st & 0x03, "RB")) if on]
    alarms = [name for bit, name in ((0x02, "Overtemperature"), (0x40, "Inverter fault"), (0x80, "Short circuit")) if fault & bit]
    return " ".join(flags), " ".join(alarms)


def variables(r: bytes, calib: float) -> dict[str, str] | None:
    """The registers 0x80 to 0x9D as NUT's variables; None when they are not of a UPS known here."""
    if len(r) != 30:
        return None
    reg = lambda a: r[a - 0x80]  # noqa: E731
    model = reg(0x9A)
    if model >= len(VA) or calib <= 0:
        return None
    volts = reg(0x9D) * (1.03 if model % 2 else 0.555)
    amps = reg(0x8C) * AMPS[model] / calib
    flags, alarm = status(reg(0x90), reg(0x91))
    v = {
        "ups.mfr": "Ragtech", "ups.model": f"Easy {VA[model]} {'M2' if model % 2 else 'TI'}",
        "ups.power.nominal": str(VA[model]), "ups.realpower.nominal": f"{VA[model] * 0.7:.0f}",
        "battery.charge": f"{reg(0x87) / 2.55:.1f}", "battery.voltage": f"{reg(0x8A) * (0.134 if model >= 8 else 0.067):.2f}",
        "input.voltage": f"{reg(0x8B) * 1.06:.1f}", "output.voltage": f"{volts:.1f}", "output.current": f"{amps:.2f}",
        "ups.load": f"{volts * amps / VA[model] * 100:.1f}", "ups.temperature": str(reg(0x8E)), "ups.status": flags,
    }
    if alarm:
        v["ups.alarm"] = alarm
    return v


# ---------------------------------------------------------------- the port

def port() -> str | None:
    """COM4: the UPS's port, when it is plugged in."""
    import winreg as w
    try:
        with w.OpenKey(w.HKEY_LOCAL_MACHINE, r"HARDWARE\DEVICEMAP\SERIALCOMM") as k:
            here = {w.EnumValue(k, i)[1] for i in range(w.QueryInfoKey(k)[1])}
        with w.OpenKey(w.HKEY_LOCAL_MACHINE, rf"SYSTEM\CurrentControlSet\Enum\USB\{VIDPID}") as k:
            ids = [w.EnumKey(k, i) for i in range(w.QueryInfoKey(k)[0])]
    except OSError:
        return None
    for i in ids:
        try:
            with w.OpenKey(w.HKEY_LOCAL_MACHINE, rf"SYSTEM\CurrentControlSet\Enum\USB\{VIDPID}\{i}\Device Parameters") as k:
                name = w.QueryValueEx(k, "PortName")[0]
        except OSError:
            continue
        if name in here:
            return name
    return None


if sys.platform == "win32":
    import ctypes
    from ctypes import wintypes as t

    _k = ctypes.WinDLL("kernel32", use_last_error=True)
    _k.CreateFileW.restype = t.HANDLE
    _k.CreateFileW.argtypes = (t.LPCWSTR, t.DWORD, t.DWORD, t.LPVOID, t.DWORD, t.DWORD, t.HANDLE)
    _k.ReadFile.argtypes = (t.HANDLE, t.LPVOID, t.DWORD, t.LPDWORD, t.LPVOID)
    _k.WriteFile.argtypes = (t.HANDLE, t.LPCVOID, t.DWORD, t.LPDWORD, t.LPVOID)
    _k.CloseHandle.argtypes = (t.HANDLE,)
    _k.PurgeComm.argtypes = (t.HANDLE, t.DWORD)

    class _DCB(ctypes.Structure):
        _fields_ = [("DCBlength", t.DWORD), ("BaudRate", t.DWORD), ("flags", t.DWORD), ("wReserved", t.WORD), ("XonLim", t.WORD),
                    ("XoffLim", t.WORD), ("ByteSize", ctypes.c_ubyte), ("Parity", ctypes.c_ubyte), ("StopBits", ctypes.c_ubyte),
                    ("chars", ctypes.c_ubyte * 5), ("wReserved1", t.WORD)]

    class _Timeouts(ctypes.Structure):
        _fields_ = [(n, t.DWORD) for n in ("interval", "read_each", "read", "write_each", "write")]

    _k.SetCommState.argtypes = (t.HANDLE, ctypes.POINTER(_DCB))
    _k.SetCommTimeouts.argtypes = (t.HANDLE, ctypes.POINTER(_Timeouts))

    def _ok(done) -> None:
        if not done:
            raise ctypes.WinError(ctypes.get_last_error())

    class Port:
        def __init__(self, name: str):
            self.h = _k.CreateFileW(rf"\\.\{name}", 0xC0000000, 0, None, 3, 0, None)
            if self.h == t.HANDLE(-1).value:
                self.h = None
                raise ctypes.WinError(ctypes.get_last_error())
            try:
                # flags: only fBinary, so DTR and RTS are held low and no byte means anything to Windows
                _ok(_k.SetCommState(self.h, _DCB(DCBlength=ctypes.sizeof(_DCB), BaudRate=2560, flags=1, ByteSize=8)))
                _ok(_k.SetCommTimeouts(self.h, _Timeouts(50, 0, 1000, 0, 1000)))
            except OSError:
                self.close()
                raise

        def close(self) -> None:
            if self.h is not None:
                _k.CloseHandle(self.h)
                self.h = None

        def ask(self, what: str) -> bytes | None:
            """The registers of one of READS; None when the answer is late or short."""
            request, n = READS[what], t.DWORD()
            _ok(_k.PurgeComm(self.h, 0x0C))
            _ok(_k.WriteFile(self.h, request, len(request), ctypes.byref(n), None))
            got, buf, until = b"", ctypes.create_string_buffer(64), time.monotonic() + 2
            while time.monotonic() < until:
                _ok(_k.ReadFile(self.h, buf, len(buf), ctypes.byref(n), None))
                got += buf.raw[:n.value]
                at = got.find(0xAA)
                if at >= 0 and len(got) - at > request[4]:
                    return got[at + 1:at + 1 + request[4]]
            return None


if __name__ == "__main__":          # one look, for a person
    p = Port(port())
    try:
        main_, calib_ = p.ask(MAIN), p.ask(CALIB)
        print(main_ and main_.hex(" "), calib_, main_ and variables(main_, calib_[0] if calib_ else 16), sep="\n")
    finally:
        p.close()
