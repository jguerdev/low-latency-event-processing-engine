#ifndef SHOTCALLERCPP_LINE_WRITER_H
#define SHOTCALLERCPP_LINE_WRITER_H

#include <fstream>
#include <string>

#include "engine.h"

// Opens output/YYYY-MM-DD_HH-MM-SS.txt, named for the local time, and returns its path.
std::string open_output_file(std::ofstream& file);

// Returns a callback that writes one audit line per message; status lines are
// prefixed with STATUS so they are easy to filter. The file must outlive the callback.
MessageCallback make_shotcall_writer(std::ofstream& file);

#endif
