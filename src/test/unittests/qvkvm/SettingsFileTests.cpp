/*
 * Quantum vKVM -- mouse and keyboard sharing utility
 *
 * This package is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * found in the file LICENSE that should have accompanied this file.
 *
 * This package is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#include "qvkvm/SettingsFile.h"
#include "qvkvm/ArgParser.h"
#include "qvkvm/ClientArgs.h"
#include "qvkvm/ServerArgs.h"
#include "io/filesystem.h"

#include <fstream>
#include <system_error>
#include <string>

#include <gtest/gtest.h>

namespace qvkvm {

TEST(SettingsFileTests, reads_values_as_qsettings_writes_them)
{
    SettingsFile settings;
    settings.parse("[General]\r\n"
                   "screenName=Hatt-PC\r\n"
                   "port=24801\r\n"
                   "interface=\r\n"
                   "quoted=\"a, b \"\r\n"
                   "escaped=caf\\xe9\r\n"
                   "utf8=caf\xC3\xA9\r\n"
                   "path=C:\\\\Users\\\\x\r\n"
                   "at=@@x\r\n"
                   "; a comment\r\n"
                   "[internalConfig]\r\n"
                   "enableDragAndDrop=false\r\n"
                   "screenArray\\1\\name=pc\r\n");

    EXPECT_EQ("Hatt-PC", settings.get("screenName"));
    EXPECT_EQ(24801, settings.get_int("port", 0));
    EXPECT_TRUE(settings.has("interface"));
    EXPECT_EQ("", settings.get("interface", "x"));
    EXPECT_EQ("a, b ", settings.get("quoted"));
    EXPECT_EQ("caf\xC3\xA9", settings.get("escaped"));
    EXPECT_EQ("caf\xC3\xA9", settings.get("utf8"));
    EXPECT_EQ("C:\\Users\\x", settings.get("path"));
    EXPECT_EQ("@x", settings.get("at"));
    EXPECT_FALSE(settings.get_bool("internalConfig/enableDragAndDrop", true));
    EXPECT_EQ("pc", settings.get("internalConfig/screenArray/1/name"));
    EXPECT_TRUE(settings.get_bool("missing", true));
    EXPECT_EQ(7, settings.get_int("screenName", 7));
}

TEST(SettingsFileTests, combines_escaped_surrogate_pairs)
{
    // QSettings escapes UTF-16 code units: U+1F600 is written as a pair.
    // (it escapes a hex digit after an escape too, hence the "z")
    SettingsFile settings;
    settings.parse("[General]\n"
                   "pair=\"a\\xd83d\\xde00z\"\n"
                   "lone=\\xd83d z\n"
                   "%Ud83d%Ude00=1\n");

    EXPECT_EQ("a\xF0\x9F\x98\x80" "z", settings.get("pair"));
    EXPECT_EQ("\xEF\xBF\xBD z", settings.get("lone"));
    EXPECT_TRUE(settings.has("\xF0\x9F\x98\x80"));
}

class SettingsArgsTests : public ::testing::Test {
protected:
    void SetUp() override
    {
        profile_ = fs::temp_directory_path() / "qvkvm-settings-test";
        fs::create_directories(profile_);
    }

    void TearDown() override
    {
        std::error_code ec;
        fs::remove_all(profile_, ec);
    }

    void write(const std::string& text)
    {
        std::ofstream file;
        open_utf8_path(file, profile_ / SettingsFile::kFileName,
                       std::ios_base::out | std::ios_base::binary);
        file << text;
    }

    fs::path profile_;
};

TEST_F(SettingsArgsTests, server_reads_settings_and_options_override_them)
{
    write("[General]\n"
          "screenName=desk\n"
          "port=24801\n"
          "interface=10.0.0.2\n"
          "logLevel=4\n"
          "cryptoEnabled=false\n"
          "requireClientCertificate=true\n"
          "mirrorSelection=false\n");

    const std::string profile = profile_.u8string();
    const char* argv[] = { "qvkvms", "--settings", "--profile-dir", profile.c_str(),
                           "--name", "other" };
    ArgParser parser(nullptr);
    ServerArgs args;

    ASSERT_TRUE(parser.parseServerArgs(args, 6, argv));

    EXPECT_EQ("other", args.m_name);
    EXPECT_EQ("[10.0.0.2]:24801", args.network_address);
    EXPECT_STREQ("DEBUG", args.m_logFilter);
    EXPECT_FALSE(args.m_enableCrypto);
    EXPECT_TRUE(args.check_client_certificates);
    EXPECT_FALSE(args.m_mirrorSelection);
    EXPECT_EQ((profile_ / SettingsFile::kServerLayoutName).u8string(), args.m_configFile);
}

TEST_F(SettingsArgsTests, client_reads_the_server_to_connect_to)
{
    write("[General]\n"
          "port=24802\n"
          "serverHostname=typed\n"
          "connectTo=found\n");

    const std::string profile = profile_.u8string();
    const char* argv[] = { "qvkvmc", "--settings", "--profile-dir", profile.c_str() };
    ArgParser parser(nullptr);
    ClientArgs args;

    ASSERT_TRUE(parser.parseClientArgs(args, 4, argv));

    EXPECT_EQ("[found]:24802", args.network_address);
}

TEST_F(SettingsArgsTests, missing_settings_file_is_an_error)
{
    const std::string profile = (profile_ / "missing").u8string();
    const char* argv[] = { "qvkvms", "--settings", "--profile-dir", profile.c_str() };
    ArgParser parser(nullptr);
    ServerArgs args;

    EXPECT_FALSE(parser.parseServerArgs(args, 4, argv));
}

} // namespace qvkvm
