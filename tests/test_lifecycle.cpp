#include <gtest/gtest.h>

#include <cerrno>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>

#include "line_reader.h"

namespace ch = std::chrono;
namespace fs = std::filesystem;

namespace {

// Creates a unique temporary directory that is removed at scope exit.
class TempDirectory {
public:
    TempDirectory()
    {
        std::string path_template = (fs::temp_directory_path() / "shotcaller_test_XXXXXX").string();
        if (mkdtemp(path_template.data()) == nullptr) {
            throw std::system_error(errno, std::generic_category(), "mkdtemp");
        }
        path_ = path_template;
    }

    ~TempDirectory()
    {
        std::error_code error;
        fs::remove_all(path_, error);
    }

    [[nodiscard]] const fs::path& path() const { return path_; }

private:
    fs::path path_;
};

void write_file(const fs::path& path, const std::string& contents)
{
    std::ofstream file(path);
    file << contents;
}

} // namespace

TEST(Lifecycle, SelectLatestLog_ChoosesNewestWoWLog)
{
    const TempDirectory directory;
    const fs::path older = directory.path() / "WoWCombatLog.txt";
    const fs::path newer = directory.path() / "WoWCombatLog-2.txt";
    write_file(older, "older\n");
    write_file(newer, "newer\n");

    const auto now = fs::file_time_type::clock::now();
    fs::last_write_time(older, now - std::chrono::hours { 2 });
    fs::last_write_time(newer, now - std::chrono::hours { 1 });

    EXPECT_EQ(select_latest_log(directory.path().string()), newer.string());
    // An up-to-date current path is returned unchanged.
    EXPECT_EQ(select_latest_log(directory.path().string(), newer.string()), newer.string());
}

TEST(Lifecycle, SelectLatestLog_IgnoresOtherFiles)
{
    const TempDirectory directory;
    const fs::path unrelated = directory.path() / "notes.txt";
    const fs::path log       = directory.path() / "WoWCombatLog.txt";
    write_file(unrelated, "not a log\n");
    write_file(log, "log\n");

    const auto now = fs::file_time_type::clock::now();
    fs::last_write_time(unrelated, now + std::chrono::hours { 1 });

    EXPECT_EQ(select_latest_log(directory.path().string()), log.string());
}

TEST(Lifecycle, SelectLatestLog_NoLogsReturnsEmpty)
{
    const TempDirectory directory;
    EXPECT_EQ(select_latest_log(directory.path().string()), "");
    EXPECT_EQ(select_latest_log((directory.path() / "missing").string()), "");
}

TEST(Lifecycle, ReadCompleteLine_WaitsForTheRestOfAHalfWrittenLine)
{
    const TempDirectory directory;
    const fs::path log = directory.path() / "WoWCombatLog.txt";
    std::ofstream writer { log };
    std::ifstream reader { log };
    std::string line;

    writer << "first\nhalf" << std::flush;
    EXPECT_TRUE(read_complete_line(reader, line));
    EXPECT_EQ(line, "first");
    EXPECT_FALSE(read_complete_line(reader, line));

    writer << "-written\n"
           << std::flush;
    EXPECT_TRUE(read_complete_line(reader, line));
    EXPECT_EQ(line, "half-written");
    EXPECT_FALSE(read_complete_line(reader, line));
}

TEST(Lifecycle, MonitorFile_ReplayHandlesEveryLineUntilStrictViolation)
{
    const TempDirectory directory;
    const fs::path log = directory.path() / "WoWCombatLog.txt";
    write_file(log,
        "6/14/2025 18:03:13.665-4  CHALLENGE_MODE_START,\"Cinderbrew Meadery\",2661,506,13,[9,10,147]\n"
        "\n"
        "not a combat log line\n"
        "6/14/2025 18:05:58.129-4  ENCOUNTER_START,2900,\"Brewmaster Aldryr\",8,3,2661\r\n");

    ShotCallEngine engine { ch::milliseconds { 2500 }, ch::milliseconds { 1000 },
        ch::milliseconds { 3000 }, ch::milliseconds { 25000 }, true };
    monitor_file(directory.path().string(), log.string(), engine, std::stop_token { }, true);

    EXPECT_TRUE(engine.party_status().in_run);
    EXPECT_TRUE(engine.strict_party_violation());
}

TEST(Lifecycle, MonitorFile_ReturnsWhenStopFlagSet)
{
    const TempDirectory directory;
    const fs::path log = directory.path() / "WoWCombatLog.txt";
    write_file(log, "");

    ShotCallEngine engine;
    stop_requested = 1;
    monitor_file(directory.path().string(), log.string(), engine, std::stop_token { }, false);
    stop_requested = 0;
}

TEST(Lifecycle, MonitorFile_ReturnsWhenStopTokenRequested)
{
    const TempDirectory directory;
    const fs::path log = directory.path() / "WoWCombatLog.txt";
    write_file(log, "");

    ShotCallEngine engine;
    std::stop_source source;
    source.request_stop();
    monitor_file(directory.path().string(), log.string(), engine, source.get_token(), false);
}
