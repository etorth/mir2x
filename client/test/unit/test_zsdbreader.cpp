#include <catch2/catch_test_macros.hpp>
#include <array>
#include <memory>
#include <random>
#include <string>
#include <vector>
#include <cstdint>
#include <fstream>
#include <filesystem>
#include "zsdb.hpp"
#include "zsdbsdlreader.hpp"

namespace
{
    struct TempDir
    {
        const std::filesystem::path path = std::filesystem::temp_directory_path() / ("mir2x_test_zsdbreader_" + std::to_string(std::random_device{}()));

        TempDir()
        {
            std::filesystem::create_directories(path / "data");
        }

        ~TempDir()
        {
            std::error_code ec;
            std::filesystem::remove_all(path, ec);
        }
    };

    void writeFile(const std::filesystem::path &path, const std::vector<uint8_t> &data)
    {
        std::ofstream f(path, std::ios::binary);
        f.write(reinterpret_cast<const char *>(data.data()), static_cast<std::streamsize>(data.size()));
    }
}

TEST_CASE("ZSDB reads the same entries through the file and the SDL reader")
{
    const TempDir dir;

    std::vector<uint8_t> text;
    for(const std::string line = "mir2x zsdb reader test line\n"; text.size() < 4096;){
        text.insert(text.end(), line.begin(), line.end());
    }

    std::vector<uint8_t> noise(4096);
    std::mt19937 rng(42);
    for(auto &b: noise){
        b = static_cast<uint8_t>(rng());
    }

    writeFile(dir.path / "data" / "text.txt", text);
    writeFile(dir.path / "data" / "noise.bin", noise);

    const auto dbPath = (dir.path / "test.zsdb").string();
    ZSDB::buildDB(dbPath.c_str(), "", (dir.path / "data").string().c_str(), "", 3, 0.99);

    const auto checkDB = [&](std::unique_ptr<ZSDBReader> reader)
    {
        ZSDB db(std::move(reader));

        // covers both ZSDB read paths: noise doesn't compress and is stored as is
        const auto entryList = db.getEntryList();
        REQUIRE(entryList.size() == 2);
        CHECK(std::string(entryList[0].fileName) == "noise.bin");
        CHECK(!(entryList[0].attribute & ZSDB::F_COMPRESSED));
        CHECK(std::string(entryList[1].fileName) == "text.txt");
        CHECK( (entryList[1].attribute & ZSDB::F_COMPRESSED));

        std::vector<uint8_t> buf;
        REQUIRE(db.decomp("text.txt", 0, &buf));
        CHECK(buf == text);

        REQUIRE(db.decomp("noise.bin", 0, &buf));
        CHECK(buf == noise);

        CHECK(!db.decomp("missing.bin", 0, &buf));
    };

    SECTION("file reader")
    {
        checkDB(std::make_unique<ZSDBFileReader>(dbPath.c_str()));
    }

    SECTION("SDL reader")
    {
        checkDB(std::make_unique<ZSDBSDLReader>(dbPath.c_str()));
    }
}

TEST_CASE("ZSDBSDLReader throws for a missing file and a read past the end")
{
    const TempDir dir;
    CHECK_THROWS(ZSDBSDLReader((dir.path / "missing.zsdb").string().c_str()));

    writeFile(dir.path / "data.bin", {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15});
    ZSDBSDLReader reader((dir.path / "data.bin").string().c_str());

    std::array<uint8_t, 8> buf {};
    reader.read(4, buf.data(), buf.size());
    CHECK(buf == std::array<uint8_t, 8>{4, 5, 6, 7, 8, 9, 10, 11});

    CHECK_THROWS(reader.read(12, buf.data(), buf.size()));
}
