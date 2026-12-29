#pragma once
#include <memory>

namespace deep {

class Server {          // answers from a thread of its own, asleep until someone asks
public:
    Server();
    ~Server();
    Server(const Server &) = delete;
    Server &operator=(const Server &) = delete;

private:
    struct Inside;
    std::unique_ptr<Inside> m;
};

}  // namespace deep
