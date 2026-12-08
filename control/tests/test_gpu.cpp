#include "gpuargs.h"

#include <cstdio>

static int failed = 0;
#define CHECK(x) do { if (!(x)) { std::printf("line %d: %s\n", __LINE__, #x); ++failed; } } while (0)

using gpuargs::Command;
using gpuargs::parse;

int main() {
    std::string e;
    {   // nothing: status
        const auto a = parse({}, e);
        CHECK(a && a->command == Command::Status);
    }
    {   // the boot task's line
        const auto a = parse({"apply", "--core", "+350", "--mem", "2500", "--max", "3000", "--log", "C:\\ProgramData\\BArch\\gpu.log"}, e);
        CHECK(a && a->command == Command::Apply && a->core == 350 && a->mem == 2500 && a->max == 3000);
        CHECK(a && a->log == "C:\\ProgramData\\BArch\\gpu.log");
    }
    {   // a negative offset, no limit
        const auto a = parse({"apply", "--core", "-100", "--mem", "0"}, e);
        CHECK(a && a->core == -100 && a->mem == 0 && a->max == 0);
    }
    CHECK(!parse({"apply", "--core", "350"}, e));                     // no --mem: never half a setting
    CHECK(!parse({"apply", "--core", "35O", "--mem", "0"}, e));       // not a number
    CHECK(!parse({"apply", "--core", "350", "--mem", "0", "--max", "300"}, e));  // a limit that would cripple the card
    CHECK(!parse({"apply", "--core"}, e));
    CHECK(!parse({"reset", "--core", "350"}, e));                     // reset takes no values
    CHECK(!parse({"overclock"}, e));
    {
        const auto a = parse({"reset", "--log", "x.log"}, e);
        CHECK(a && a->command == Command::Reset && a->log == "x.log");
    }
    return failed ? 1 : 0;
}
