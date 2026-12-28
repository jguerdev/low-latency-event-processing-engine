#include <cstddef>
#include <cstdint>
#include <string_view>

#include "parser.h"

// libFuzzer entry point: parses arbitrary bytes as one log line.
extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size)
{
    parse_line({ reinterpret_cast<const char*>(data), size });
    return 0;
}
