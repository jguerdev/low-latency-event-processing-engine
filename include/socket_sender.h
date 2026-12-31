#ifndef SHOTCALLERCPP_SOCKET_SENDER_H
#define SHOTCALLERCPP_SOCKET_SENDER_H

#include <string>

#include "engine.h"

// Returns a callback that sends each message to the Discord bot over its own TCP
// connection. Short timeouts keep the scheduler from blocking when the bot is
// unavailable; undelivered messages are dropped.
MessageCallback make_socket_sender(
    const std::string& host = "127.0.0.1", int port = 9999);

#endif
