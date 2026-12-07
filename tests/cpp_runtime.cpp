#include <cstdio>
#include <numeric>
#include <stdexcept>
#include <string>
#include <vector>

int main()
{
    std::vector<int> values{3, 5, 8, 13, 21};
    std::string message(128, 'r');
    if (std::accumulate(values.begin(), values.end(), 0) != 50) return 1;
    try {
        throw std::runtime_error(message);
    } catch (const std::exception &error) {
        if (message != error.what()) return 2;
    }
    std::puts("Static C++ allocation and exception runtimes passed.");
    return 0;
}
