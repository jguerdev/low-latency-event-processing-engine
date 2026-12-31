#ifndef SHOTCALLERCPP_PROTOCOL_H
#define SHOTCALLERCPP_PROTOCOL_H

#include <string>

#include "engine.h"

// Serializes one message for the Discord bot as a single-line JSON object ending in '\n'.
std::string serialize_message(const EngineMessage& message);

#endif
