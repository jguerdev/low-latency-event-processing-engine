#include "protocol.h"

#include <chrono>
#include <format>
#include <string>
#include <string_view>

namespace ch = std::chrono;

namespace {

// Escapes a string for use inside a JSON double-quoted value.
std::string escape_json(std::string_view text)
{
    constexpr unsigned char first_printable = 0x20;

    std::string escaped;
    escaped.reserve(text.size());
    for (const char character : text) {
        switch (character) {
        case '"':
            escaped += "\\\"";
            break;
        case '\\':
            escaped += "\\\\";
            break;
        case '\b':
            escaped += "\\b";
            break;
        case '\f':
            escaped += "\\f";
            break;
        case '\n':
            escaped += "\\n";
            break;
        case '\r':
            escaped += "\\r";
            break;
        case '\t':
            escaped += "\\t";
            break;
        default:
            if (static_cast<unsigned char>(character) < first_printable) {
                escaped += std::format("\\u{:04x}", static_cast<unsigned char>(character));
            } else {
                escaped += character;
            }
        }
    }
    return escaped;
}

}

std::string serialize_message(const EngineMessage& message)
{
    if (message.type == MessageType::PartyStatus) {
        return std::format(
            R"({{"v":1,"type":"party_status","text":"{}"}})"
            "\n",
            escape_json(message.text));
    }

    const auto due_ms
        = ch::duration_cast<ch::milliseconds>(message.due.time_since_epoch()).count();
    return std::format(
        R"({{"v":1,"type":"shotcall","text":"{}","enemy":"{}","spell":{},"mechanic":"{}","due_ms":{},"call_id":{}}})"
        "\n",
        escape_json(message.text), escape_json(message.enemy_guid), message.spell_id,
        message.mechanic, due_ms, message.call_id);
}
