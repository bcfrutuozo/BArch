// What the processor says of itself (CPUID): any program may ask, the same on both systems
#include "part.h"

#include <array>

#ifdef _MSC_VER
#include <intrin.h>
#elif defined(__x86_64__)
#include <cpuid.h>
#endif

namespace monitor {

QString silicon(int family, int model) {          // AMD's, whose numbers tell the design
    if (family == 0x1A) return model >= 0x40 && model < 0x50 ? "Zen 5, Granite Ridge: 4 nm cores, 6 nm I/O" : model >= 0x20 && model < 0x30 ? "Zen 5, Strix Point: 4 nm" : model >= 0x70 && model < 0x80 ? "Zen 5, Strix Halo: 4 nm" : "Zen 5";
    if (family == 0x19) return model >= 0x60 && model < 0x70 ? "Zen 4, Raphael: 5 nm cores, 6 nm I/O" : model >= 0x70 && model < 0x80 ? "Zen 4, Phoenix: 4 nm" : model >= 0x20 && model < 0x30 ? "Zen 3, Vermeer: 7 nm cores, 12 nm I/O" : model >= 0x50 && model < 0x60 ? "Zen 3, Cezanne: 7 nm" : QString();
    if (family == 0x17) return model >= 0x70 && model < 0x80 ? "Zen 2, Matisse: 7 nm cores, 12 nm I/O" : model >= 0x30 ? "Zen 2" : "Zen";
    return {};
}

void chip(Part *p) {
#if defined(_MSC_VER) || defined(__x86_64__)
    const auto ask = [](unsigned leaf, unsigned sub = 0) {
        std::array<unsigned, 4> r{};
#ifdef _MSC_VER
        int v[4]{};
        __cpuidex(v, int(leaf), int(sub));
        for (int i = 0; i < 4; ++i) r[size_t(i)] = unsigned(v[i]);
#else
        __cpuid_count(leaf, sub, r[0], r[1], r[2], r[3]);
#endif
        return r;
    };
    const unsigned most = ask(0)[0], extended = ask(0x80000000)[0];
    const auto one = ask(1), seven = most >= 7 ? ask(7) : std::array<unsigned, 4>{}, more = most >= 7 ? ask(7, 1) : std::array<unsigned, 4>{}, amd = extended >= 0x80000001 ? ask(0x80000001) : std::array<unsigned, 4>{};
    const bool ryzen = ask(0)[1] == 0x68747541;          // "Auth"
    const int family = int(one[0] >> 8 & 15) + ((one[0] >> 8 & 15) == 15 ? int(one[0] >> 20 & 255) : 0), model = int(one[0] >> 4 & 15) | int(one[0] >> 16 & 15) << 4;
    if (ryzen) p->row("Design", silicon(family, model));
    p->row("Family, model, stepping", QString("%1, %2, %3 (CPUID %4)").arg(family).arg(model).arg(one[0] & 15).arg(QString::number(one[0], 16).toUpper()));

    if (ryzen ? extended >= 0x8000001D && amd[2] >> 22 & 1 : most >= 4) for (unsigned i = 0; i < 6; ++i) {
        const auto c = ask(ryzen ? 0x8000001D : 4, i);
        const unsigned kind = c[0] & 31, level = c[0] >> 5 & 7, ways = (c[1] >> 22) + 1, line = (c[1] & 0xFFF) + 1;
        if (!kind) break;
        const double kb = double(ways) * ((c[1] >> 12 & 0x3FF) + 1) * line * (c[2] + 1) / 1024;
        if (level < 3) p->row(QString("L%1 cache%2, each core").arg(level).arg(kind == 1 ? ", data" : kind == 2 ? ", code" : ""), QString("%1, %2 ways, lines of %3 bytes").arg(kb >= 1024 ? QString::number(kb / 1024) + " MB" : QString::number(kb) + " KB").arg(ways).arg(line));
    }
    if (ryzen && extended >= 0x80000006) {
        const auto first = ask(0x80000005), second = ask(0x80000006);
        // Zen 5's no longer fit in the field: a bit says they are in 32s, and Hyper-V, which Windows itself runs over, hides that bit
        const unsigned times = (extended >= 0x80000021 && ask(0x80000021)[0] >> 14 & 1) || (family == 0x1A && one[2] >> 31) ? 32 : 1;
        p->row("Pages it remembers (TLB)", QString("%1 of data and %2 of code, then %3 and %4").arg(first[1] >> 16 & 255).arg(first[1] & 255).arg((second[1] >> 16 & 0xFFF) * times).arg((second[1] & 0xFFF) * times));
    }
    if (extended >= 0x80000008) { const unsigned a = ask(0x80000008)[0]; p->row("Addresses", QString("%1 bits of memory, %2 virtual").arg(a & 255).arg(a >> 8 & 255)); }

    const auto list = [&](const QString &k, std::initializer_list<std::pair<unsigned, const char *>> all) { QStringList l; for (const auto &[has, said] : all) if (has & 1) l << said; p->row(k, l.join(", ")); };
    list("Vectors", {{one[2] >> 0, "SSE3"}, {one[2] >> 9, "SSSE3"}, {one[2] >> 19, "SSE4.1"}, {one[2] >> 20, "SSE4.2"}, {one[2] >> 28, "AVX"}, {one[2] >> 12, "FMA3"}, {one[2] >> 29, "F16C"}, {seven[1] >> 5, "AVX2"}, {more[0] >> 4, "AVX-VNNI"}});
    list("AVX-512", {{seven[1] >> 16, "F"}, {seven[1] >> 17, "DQ"}, {seven[1] >> 21, "IFMA"}, {seven[1] >> 28, "CD"}, {seven[1] >> 30, "BW"}, {seven[1] >> 31, "VL"}, {seven[2] >> 1, "VBMI"}, {seven[2] >> 6, "VBMI2"}, {seven[2] >> 11, "VNNI"}, {seven[2] >> 12, "BITALG"}, {seven[2] >> 14, "VPOPCNTDQ"}, {seven[3] >> 8, "VP2INTERSECT"}, {more[0] >> 5, "BF16"}, {seven[3] >> 23, "FP16"}});
    list("Ciphers and numbers", {{one[2] >> 25, "AES"}, {seven[2] >> 9, "VAES"}, {one[2] >> 1, "PCLMULQDQ"}, {seven[2] >> 10, "VPCLMULQDQ"}, {seven[1] >> 29, "SHA"}, {seven[2] >> 8, "GFNI"}, {one[2] >> 30, "RDRAND"}, {seven[1] >> 18, "RDSEED"}, {seven[1] >> 3, "BMI1"}, {seven[1] >> 8, "BMI2"}, {seven[1] >> 19, "ADX"}, {one[2] >> 23, "POPCNT"}});
    list("Protections", {{seven[1] >> 7, "SMEP"}, {seven[1] >> 20, "SMAP"}, {seven[2] >> 2, "UMIP"}, {seven[2] >> 7, "Shadow stacks"}, {amd[3] >> 20, "NX"}, {seven[2] >> 3, "Memory keys"}});
    list("Virtual machines", {{ryzen ? amd[2] >> 2 : 0u, "AMD-V"}, {ryzen ? 0u : one[2] >> 5, "VT-x"}, {ryzen && extended >= 0x8000000A ? ask(0x8000000A)[3] : 0u, "nested pages"}});
    p->row("This system itself runs", one[2] >> 31 ? "over a hypervisor" : "");
#else
    Q_UNUSED(p)
#endif
}

}  // namespace monitor
