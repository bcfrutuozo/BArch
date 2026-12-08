// barch-gpu's command line, apart from NVML so the tests need no GPU. Pure.
//
//   barch-gpu status
//   barch-gpu apply --core <MHz> --mem <MHz> [--max <MHz>] [--log <file>]
//   barch-gpu reset [--log <file>]
#pragma once
#include <charconv>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace gpuargs {

enum class Command { Status, Apply, Reset };

struct Args {
    Command command = Command::Status;
    int core = 0;               // graphics clock offset, MHz, on every performance state the card has
    int mem = 0;                // memory clock offset, MHz, as nvidia-smi reports the memory clock (Afterburner's unit)
    int max = 0;                // highest graphics clock allowed (nvidia-smi -lgc 0,<max>); 0 = leave the lock alone
    std::string log;            // a file to append what was done to (the boot task has no console)
};

inline std::optional<int> number(std::string_view s) {
    int v = 0;
    if (!s.empty() && s.front() == '+') s.remove_prefix(1);
    const auto [end, ec] = std::from_chars(s.data(), s.data() + s.size(), v);
    if (ec != std::errc() || end != s.data() + s.size()) return std::nullopt;
    return v;
}

// nullopt: a usage error, with why in error
inline std::optional<Args> parse(const std::vector<std::string> &argv, std::string &error) {
    Args a;
    if (argv.empty() || argv[0] == "status") a.command = Command::Status;
    else if (argv[0] == "apply") a.command = Command::Apply;
    else if (argv[0] == "reset") a.command = Command::Reset;
    else {
        error = "unknown command: " + argv[0];
        return std::nullopt;
    }
    bool core = false, mem = false;
    for (size_t i = 1; i < argv.size(); ++i) {
        const std::string &opt = argv[i];
        if (i + 1 >= argv.size()) {
            error = opt + " needs a value";
            return std::nullopt;
        }
        const std::string &val = argv[++i];
        if (opt == "--log") {
            a.log = val;
            continue;
        }
        const auto n = number(val);
        if (!n) {
            error = opt + ": not a number: " + val;
            return std::nullopt;
        }
        if (opt == "--core") a.core = *n, core = true;
        else if (opt == "--mem") a.mem = *n, mem = true;
        else if (opt == "--max") a.max = *n;
        else {
            error = "unknown option: " + opt;
            return std::nullopt;
        }
    }
    if (a.command == Command::Apply && (!core || !mem)) {
        error = "apply needs --core and --mem";
        return std::nullopt;
    }
    if (a.command != Command::Apply && (core || mem || a.max)) {
        error = "--core, --mem and --max go with apply";
        return std::nullopt;
    }
    if (a.max < 0 || (a.max && a.max < 1000)) {
        error = "--max is a clock in MHz (e.g. 3000)";
        return std::nullopt;
    }
    return a;
}

}  // namespace gpuargs
