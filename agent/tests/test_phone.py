"""agent/phone.py: what an iPhone and an Android tell, by the cable and by Bluetooth. Every number here is made up.

    python3 -m unittest discover -s agent/tests
"""
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import phone  # noqa: E402

MAIN = {"DeviceName": "Test", "ProductType": "iPhone17,2", "ProductVersion": "26.2", "BuildVersion": "23C55", "SerialNumber": "ABC123",
        "MobileSubscriberCountryCode": "724", "MobileSubscriberNetworkCode": "05", "IntegratedCircuitCardIdentity": "89550000000000000001",
        "InternationalMobileEquipmentIdentity": "350000000000001", "BluetoothAddress": "aa:bb:cc:00:00:01", "SIMStatus": "kCTSIMSupportSIMStatusReady"}
GETPROP = """[ro.product.manufacturer]: [samsung]
[ro.product.model]: [SM-S928B]
[ro.build.version.release]: [16]
[ro.build.version.security_patch]: [2026-11-01]
[ro.serialno]: [R5TEST]
[gsm.operator.alpha]: [Vivo,]
[gsm.sim.state]: [LOADED,ABSENT]
"""
BATTERY = """Current Battery Service state:
  AC powered: false
  USB powered: true
  status: 2
  health: 2
  level: 81
  scale: 100
  temperature: 287
  mSavedBatteryAsoc: 97
"""
DF = """Filesystem     1K-blocks     Used Available Use% Mounted on
/dev/block/dm-60 500000000 100000000 400000000  20% /data
"""
RADIO = "  mSignalStrength=SignalStrength:{mCdma=CellSignalStrengthCdma: cdmaDbm=2147483647 level=0,mLte=CellSignalStrengthLte: rssi=-65 rsrp=-95 rsrq=-10 level=3,primary=CellSignalStrengthLte}\n"
SIMS = "Row: 0 sim_id=0, icc_id=89550000000000000002, number=+5511900000000\nRow: 1 sim_id=-1, icc_id=89550000000000000003, number=\n"


def values(p):
    return {r["key"]: r["value"] for r in phone.rows(p)}


def reasons(p):
    return {r["key"]: r["why"] for r in phone.rows(p)}


class IPhone(unittest.TestCase):
    def test_cable(self):
        f = phone.ios_facts(MAIN, {"TotalDiskCapacity": 256_000_000_000, "TotalDataAvailable": 56_000_000_000},
                            {"BatteryCurrentCapacity": 70, "BatteryIsCharging": True},
                            {"DesignCapacity": 4600, "NominalChargeCapacity": 4370, "CycleCount": 210, "Temperature": 2950})
        self.assertEqual((f["model"], f["system"], f["operator"], f["sim"]), ("iPhone 16 Pro Max (iPhone17,2)", "iOS 26.2 (23C55)", "Claro", "Ready"))
        self.assertEqual((f["used"], f["free"], f["health"], f["cycles"], f["temp"]), ("200.0 GB", "56.0 GB", "95% (4370 of 4600 mAh)", "210", "29.5 °C"))
        self.assertEqual((f["level"], f["power"]), (70, "Charging"))

    def test_battery_one_level_down(self):
        f = phone.ios_facts(MAIN, gauge={"CycleCount": 393, "BatteryData": {"DesignCapacity": 4630, "NominalChargeCapacity": 4305}})
        self.assertEqual((f["health"], f["cycles"]), ("93% (4305 of 4630 mAh)", "393"))

    def test_more(self):
        gauge = {"Voltage": 4240, "InstantAmperage": (1 << 64) - 250, "ExternalConnected": True, "AdapterDetails": {"Watts": 3, "AdapterVoltage": 5000, "Current": 500}}
        f = phone.ios_facts({**MAIN, "SIM1IsEmbedded": True, "PasswordProtected": True}, gauge=gauge,
                            more={"Language": "en-BR", "Locale": "en_BR", "CloudBackupEnabled": "True", "LastCloudBackupDate": "820043909", "PhotoUsage": 4053254190})
        self.assertEqual((f["voltage"], f["current"], f["charger"], f["sim"]), ("4.24 V", "250 mA out", "3 W (5 V, 0.5 A)", "Ready, eSIM"))
        self.assertEqual((f["language"], f["photos"], f["passcode"]), ("en-BR · en_BR", "4.1 GB", "Set"))
        self.assertRegex(f["cloud"], r"^On, last 2[67] Dec 2026")

    def test_unknown_model_and_operator(self):
        f = phone.ios_facts({"ProductType": "iPhone99,1", "MobileSubscriberCountryCode": "310", "MobileSubscriberNetworkCode": "410"})
        self.assertEqual((f["model"], f["operator"]), ("iPhone99,1", "310-410"))
        self.assertNotIn("used", f)


class Android(unittest.TestCase):
    def test_cable(self):
        f = phone.android_facts(GETPROP, BATTERY, DF, RADIO, SIMS)
        self.assertEqual((f["model"], f["system"], f["operator"], f["sim"]), ("Samsung SM-S928B", "Android 16", "Vivo", "Ready / None"))
        self.assertEqual((f["level"], f["power"], f["temp"], f["health"]), (81, "Charging", "28.7 °C", "97%"))
        self.assertEqual((f["signal"], f["iccid"], f["line"]), ("3 of 4 (-65 dBm)", "89550000000000000002", "+5511900000000"))
        self.assertNotIn("iccid2", f)
        self.assertEqual((f["used"], f["free"]), ("102.4 GB", "409.6 GB"))

    def test_the_kernels_capacity_wins(self):
        f = phone.android_facts(GETPROP, BATTERY, full="4500000\n", design="5000000\n", cycles="120\n")
        self.assertEqual((f["health"], f["cycles"]), ("90% (4500 of 5000 mAh)", "120"))

    def test_a_samsungs_battery(self):
        f = phone.android_facts("[persist.sys.timezone]: [America/Sao_Paulo]\n[persist.sys.locale]: [en-US]",
                                "  level: 25\n  scale: 100\n  voltage: 3810\n  current now: -469200\n12-27 x: level:24, cycle_count:1, a\n12-27 y: level:25, cycle_count:2, a\n")
        self.assertEqual((f["voltage"], f["current"], f["cycles"], f["zone"], f["language"]), ("3.81 V", "469 mA out", "2", "America/Sao_Paulo", "en-US"))

    def test_nothing_told(self):
        self.assertEqual({k for k in phone.android_facts("", "", "", "", "")} - {"name", "model"}, set())

    def test_usb_name(self):
        self.assertEqual([phone.usb_name(*x) for x in (("SAMSUNG", "SAMSUNG_Android"), ("Google", "Pixel 10"), ("", ""))],
                         ["SAMSUNG Android", "Google Pixel 10", "Android"])

    def test_without_debugging(self):
        f = phone.modem_facts("AT+DEVCONINFO\r\n+DEVCONINFO: MN(SM-A000);BASE(UNKNOWN);VER(A1/B1/A1/A1);MNC(05,);MCC(724,);PRD(GTO);SN(R0TEST);"
                              "IMEI(000000000000000);UN(X);PN();CON(AT,MTP);LOCK(NONE)\r\n#OK#\r\n\r\nOK\r\n")
        self.assertEqual(f, {"model": "Samsung SM-A000", "serial": "R0TEST", "system": "Firmware A1", "imei": "0" * 15})
        self.assertEqual(phone.modem_facts("ERROR"), {})
        f = phone.files_facts("   Manufacturer: samsung\n   Model: SM-A000\n   Serial number: R0TEST\n   Friendly name: Test\n   Battery level 24 of 100 (24%)\n"
                              "      MaxCapacity: 128000000000\n      FreeSpaceInBytes: 28000000000\n")
        self.assertEqual((f["name"], f["level"], f["model"]), ("Test", 24, "Samsung SM-A000"))
        self.assertIn("used", f)
        self.assertEqual(phone.files_facts("No raw devices found.\n"), {})

    def test_usb(self):
        with tempfile.TemporaryDirectory() as d:
            def put(at, **files):
                (Path(d) / at).mkdir(parents=True)
                for k, v in files.items():
                    (Path(d) / at / k).write_text(v + "\n")
            put("1-1", idVendor="04e8", manufacturer="SAMSUNG", product="SAMSUNG_Android", serial="R5")
            put("1-1/1-1:1.0", bInterfaceClass="ff", bInterfaceSubClass="42", bInterfaceProtocol="01", interface="ADB Interface")
            put("1-2", idVendor="18d1", manufacturer="Google", product="Pixel 10", serial="P1")
            put("1-2/1-2:1.0", bInterfaceClass="06", bInterfaceSubClass="01", bInterfaceProtocol="01", interface="MTP")
            put("1-3", idVendor="05ac", manufacturer="Apple Inc.", product="iPhone", serial="x")
            put("1-3/1-3:1.0", bInterfaceClass="06", bInterfaceSubClass="01", bInterfaceProtocol="01", interface="PTP")
            put("1-4", idVendor="046d", product="Mouse")
            self.assertEqual([(p["serial"], p["adb"]) for p in phone.usb_androids(d)], [("R5", True), ("P1", False)])


class Together(unittest.TestCase):
    AIR = {"os": "ios", "bluetooth": True, "facts": {"name": "Test", "bt": "AA:BB:CC:00:00:01", "level": 69, "model": "iPhone 16 Pro Max (iPhone17,2)"}}

    def test_bluetooth_asks_for_the_cable(self):
        [p] = phone.join([], [self.AIR])
        self.assertEqual((values(p)["battery"], values(p)["serial"]), ("69%", None))
        for key in ("serial", "imei", "iccid", "line", "used", "health", "system", "operator"):
            self.assertEqual(reasons(p)[key], phone.CABLE, key)
        self.assertNotIn("signal", reasons(p))           # no iPhone tells it
        self.assertNotIn("iccid2", values(p))

    def test_the_same_phone_is_one(self):
        c = {"os": "ios", "cable": True, "state": "read", "facts": phone.ios_facts(MAIN, power={"BatteryCurrentCapacity": 70})}
        [p] = phone.join([c], [self.AIR])
        self.assertTrue(p["cable"] and p["bluetooth"])
        self.assertEqual((values(p)["battery"], values(p)["serial"]), ("70%", "ABC123"))
        self.assertNotIn("health", reasons(p))           # read, and not told: no row

    def test_the_cable_knows_the_battery_better(self):
        cable = {"os": "android", "cable": True, "state": "allow", "storage": False, "facts": {"name": "SAMSUNG Android", "level": 24}}
        air = {"os": "android", "bluetooth": True, "facts": {"name": "Test", "level": 20, "about": True}}
        got = phone.join([cable], [air])[0]
        self.assertEqual((got["facts"]["name"], got["facts"]["level"], "about" in got["facts"]), ("Test", 24, False))
        self.assertEqual(phone.why(got, "used"), phone.FILES)

    def test_not_trusted_keeps_what_bluetooth_tells(self):
        [p] = phone.join([{"os": "ios", "cable": True, "state": "trust", "facts": {"name": "iPhone"}}], [self.AIR])
        self.assertEqual((values(p)["name"], reasons(p)["serial"]), ("Test", phone.TRUST))

    def test_an_iphone_and_an_android_are_two(self):
        c = {"os": "android", "cable": True, "state": "debug", "facts": {"name": "Pixel"}}
        self.assertEqual([p["os"] for p in phone.join([c], [self.AIR])], ["android", "ios"])

    def test_two_phones_in_the_bar(self):
        other = {"os": "android", "bluetooth": True, "sound": True, "facts": {"name": "Galaxy", "bt": "AA:BB:CC:00:00:02", "level": 40}}
        got = phone.bar(phone.join([], [other, self.AIR]), "AA:BB:CC:00:00:01")
        self.assertEqual([(p["name"], p["ferry"], p["level"], p["sound"]) for p in got], [("Test", True, 69, False), ("Galaxy", False, 40, True)])
        self.assertEqual(phone.bar(phone.join([], [self.AIR]), "")[0]["ferry"], False)

    def test_blueferry_is_for_an_iphone_only(self):
        droid = {**self.AIR, "os": "android"}
        self.assertEqual(phone.bar(phone.join([], [droid]), droid["facts"]["bt"].upper())[0]["ferry"], False)

    def test_whose_phone_it_is(self):
        self.assertEqual(phone.maker("\tModalias: bluetooth:v004Cp7808d1B30\n"), "apple")
        self.assertEqual(phone.maker("\tModalias: bluetooth:v0075p0100d0201\n\tManufacturerData.Key: 0x0075 (117)\n"), "other")
        self.assertEqual(phone.maker("\tManufacturerData.Key: 0x004c (76)\n"), "apple")
        self.assertEqual(phone.maker("\tIcon: phone\n"), "")

    def test_what_a_hands_free_set_is_told(self):
        f = phone.line_facts({"battery": 3, "signal": 4, "service": 1, "operator": "TIM"})
        self.assertEqual((f["level"], f["about"], f["signal"], f["operator"]), (60, True, "4 of 5", "TIM"))
        self.assertEqual(phone.line_facts({"battery": 0, "signal": 0, "service": 0})["signal"], "No network")
        air = {**self.AIR, "os": "android", "facts": {**self.AIR["facts"], **f}}
        self.assertEqual(next(r["value"] for r in phone.rows(phone.join([], [air])[0]) if r["key"] == "battery"), "About 60%")

    def test_an_address_is_an_address(self):
        self.assertFalse(phone.sound("AA:BB; rm", True))

    def test_bluez(self):
        def v(x):
            return {"data": x}
        dev = "/org/bluez/hci0/dev_X"
        objects = {dev: {"org.bluez.Device1": {"Connected": v(True), "Icon": v("phone"), "Alias": v("Test"), "Address": v("AA"), "Modalias": v("bluetooth:v004Cp7808d1B30")},
                         "org.bluez.Battery1": {"Percentage": v(55)}},
                   dev + "/service1/char2": {"org.bluez.GattCharacteristic1": {"UUID": v("00002a24-0000"), "Value": v(list(b"iPhone17,2"))}},
                   "/org/bluez/hci0/dev_Y": {"org.bluez.Device1": {"Connected": v(True), "Icon": v("audio-headset")}}}
        [p] = phone.bluez_phones(objects)
        self.assertEqual((p["os"], p["product"], p["facts"]["level"]), ("ios", "iPhone17,2", 55))


if __name__ == "__main__":
    unittest.main()
