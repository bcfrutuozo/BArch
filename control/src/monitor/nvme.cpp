// How an NVMe is doing and what it is: its SMART log and its own description (NVM Express, 5.16.1.3 and 5.17.2.1)
#include "part.h"
#include "sys.h"

#include <QLocale>
#include <QtEndian>

#include <algorithm>
#include <cmath>

namespace monitor {

bool parseSmart(const QByteArray &d, Health *h) {
    if (d.size() < 512) return false;
    const auto b = [&](int i) { return int(quint8(d[i])); };
    const auto w = [&](int i) { return b(i) | b(i + 1) << 8; };
    const auto big = [&](int i) { return double(qFromLittleEndian<quint64>(d.constData() + i)) + double(qFromLittleEndian<quint64>(d.constData() + i + 8)) * 18446744073709551616.0; };
    const double kelvin = w(1);
    if (kelvin <= 0) return false;          // all of it empty: it did not answer
    *h = {.warning = b(0), .temperature = kelvin - 273, .spare = b(3), .spareLow = b(4), .worn = b(5), .read = big(32) * 512000, .written = big(48) * 512000, .busy = big(96), .starts = big(112), .hours = big(128), .unsafe = big(144), .errors = big(160), .logged = big(176),
          .hot = double(qFromLittleEndian<quint32>(d.constData() + 192)), .critical = double(qFromLittleEndian<quint32>(d.constData() + 196))};
    return true;
}
void health(Part *p, const Health &h) {
    QStringList bad;
    for (const auto &[bit, said] : {std::pair{0, "its spare blocks are ending"}, {1, "too hot or too cold"}, {2, "it is no longer reliable"}, {3, "it only reads now"}, {4, "its cache lost its battery"}}) if (h.warning >> bit & 1) bad << said;
    const auto n = [](double v) { return QLocale(QLocale::English).toString(v, 'f', 0); };
    p->row("Health", bad.isEmpty() ? QString("Good, %1 % of its life used").arg(h.worn) : QString("Failing"), bad.isEmpty() ? h.worn >= 90 ? QString("It is near the end of what it was made to write") : QString() : "It says: " + bad.join(", ") + ". Copy what is on it");
    p->row("Temperature", QString("%1 °C").arg(h.temperature));
    p->row("Written", kit::Sys::size(h.written) + (h.hours > 24 ? QString(", some %1 a day it was on").arg(kit::Sys::size(h.written / h.hours * 24)) : "")).row("Read", kit::Sys::size(h.read));
    p->row("Spare blocks", QString("%1 %, trouble under %2 %").arg(h.spare).arg(h.spareLow), h.spare < h.spareLow ? "They ran out" : "");
    p->row("On for", QString("%1 hours, started %2 times").arg(n(h.hours), n(h.starts))).row("Turned off without warning", n(h.unsafe) + " times");
    p->row("Data errors", h.errors > 0 ? n(h.errors) : "None", h.errors > 0 ? "It could not give back what was written in it" : "");
    if (h.hot > 0 || h.critical > 0) p->row("Time too hot", QString("%1 minutes over its warning, %2 over its limit").arg(n(h.hot), n(h.critical)));
}
void controller(Part *p, const QByteArray &d) {
    if (d.size() < 4096) return;
    const auto b = [&](int i) { return int(quint8(d[i])); };
    const auto w = [&](int i) { return b(i) | b(i + 1) << 8; };
    const auto l = [&](int i) { return qFromLittleEndian<quint32>(d.constData() + i); };
    if (l(80)) p->row("Speaks", QString("NVMe %1.%2").arg(l(80) >> 16).arg(l(80) >> 8 & 255));
    if (w(266) > 273) p->row("Slows down when hot", QString("from %1 °C, and stops at %2 °C").arg(w(266) - 273).arg(w(268) - 273));
    double first = 0, last = 0;
    const int states = std::min(b(263) + 1, 32);
    for (int i = 0; i < states; ++i) { const double watts = w(2048 + 32 * i) * (b(2048 + 32 * i + 3) & 1 ? 0.0001 : 0.01); if (!i) first = watts; if (watts > 0) last = watts; }
    if (first > 0) p->row("Power", QString("%1 W at the most, %2 at rest, in %3 steps").arg(first).arg(last < 0.1 ? QString::number(last * 1000) + " mW" : QString::number(last) + " W").arg(states));
    p->row("Memory of its own", l(272) ? QString("Little: it borrows %1 MB of the computer's (HMB)").arg(l(272) / 256) : "Yes, it borrows none of the computer's");
    QStringList can;
    if (b(525) & 1) can << "write cache";
    if (w(256) & 0x10) can << "test itself";
    if (l(328) & 7) can << "erase itself (sanitize)";
    if (w(256) & 1) can << "lock itself (security)";
    p->row("Can", can.join(", "));
}

}  // namespace monitor
