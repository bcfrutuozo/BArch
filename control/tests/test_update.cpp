// What barch-theme reads out of `scripts/update.sh check`.
#include "update.h"

#include <cstdio>

static int failed = 0;
#define CHECK(x) \
    if (!(x)) { \
        std::printf("line %d: %s\n", __LINE__, #x); \
        failed = 1; \
    }

int main() {
    const auto s = update::parse("branch=main\r\nbehind=2\r\npending=0\r\ntext=2 new commit(s): a=b\r\nlocal=\r\n");
    CHECK(s.ok && s.available() && s.behind == 2 && !s.pending);
    CHECK(s.text == "2 new commit(s): a=b" && s.local.empty());
    const auto same = update::parse("branch=main\nbehind=0\npending=0\ntext=\nlocal=3 file(s) not committed\n");
    CHECK(same.ok && !same.available() && same.local == "3 file(s) not committed");
    CHECK(update::parse("behind=0\npending=1\n").available());
    CHECK(s.automatic() && same.automatic());
    CHECK(!update::parse("behind=2\npending=1\n").automatic());
    CHECK(!update::parse("behind=0\npending=0\nlocal=\n").automatic() && !update::parse("").automatic());
    CHECK(!update::parse("error=GitHub did not answer\n").ok);
    CHECK(!update::parse("").ok);
    return failed;
}
