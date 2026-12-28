#include "../code/client/cl_connectionless_print.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#define CHECK(condition) do { \
    if (!(condition)) { \
        std::fprintf(stderr, "Check failed at line %d: %s\n", __LINE__, #condition); \
        std::abort(); \
    } \
} while (false)

// Mirror MSG_ReadByte's OOB behavior without linking msg.cpp.
extern "C" int MSG_ReadByte(msg_t *msg)
{
    if (!msg || !msg->oob || msg->readcount >= msg->cursize) {
        if (msg) {
            msg->readcount = msg->cursize + 1;
        }
        return -1;
    }

    return msg->data[msg->readcount++];
}

static msg_t MakeOobMsg(std::vector<byte> &buffer, size_t readcount = 0)
{
    msg_t msg = {};
    msg.oob = qtrue;
    msg.data = buffer.empty() ? nullptr : buffer.data();
    msg.maxsize = buffer.size();
    msg.cursize = buffer.size();
    msg.readcount = readcount;
    return msg;
}

static void TestEmptyAndExhausted()
{
    std::vector<byte> empty;
    msg_t msg = MakeOobMsg(empty);
    char serverMessage[64] = "stale message";
    std::vector<std::string> chunks;

    CL_ProcessConnectionlessPrint(
        &msg, serverMessage, sizeof(serverMessage),
        [&](const char *chunk) { chunks.emplace_back(chunk); });
    CHECK(serverMessage[0] == '\0');
    CHECK(chunks.empty());

    std::vector<byte> data = {'h', 'i'};
    msg_t exhausted = MakeOobMsg(data, data.size());
    std::strcpy(serverMessage, "stale again");
    CL_ProcessConnectionlessPrint(
        &exhausted, serverMessage, sizeof(serverMessage),
        [&](const char *chunk) { chunks.emplace_back(chunk); });
    CHECK(serverMessage[0] == '\0');
    CHECK(chunks.empty());
}

static void TestShortMessage()
{
    const std::string payload = "Bad rconpassword.\n";
    std::vector<byte> data(payload.begin(), payload.end());
    msg_t msg = MakeOobMsg(data);
    char serverMessage[64] = {};
    std::vector<std::string> chunks;

    CL_ProcessConnectionlessPrint(
        &msg, serverMessage, sizeof(serverMessage),
        [&](const char *chunk) { chunks.emplace_back(chunk); });
    CHECK(chunks.size() == 1);
    CHECK(chunks[0] == payload);
    CHECK(serverMessage == payload);
}

static void TestSixtyFourPlayerRconStatus()
{
    std::string payload =
        "map: dm/mohdm6\n"
        "num score ping name            lastmsg address                                qport rate \n"
        "--- ----- ---- --------------- ------- -------------------------------------- ----- -----\n";
    std::vector<std::string> expectedIps;
    expectedIps.reserve(64);

    for (int i = 0; i < 64; ++i) {
        char addr[64];
        if (i % 4 == 0) {
            std::snprintf(addr, sizeof(addr), "[2001:db8:85a3::8a2e:370:%x]:%d", 0x1000 + i, 12200 + i);
        } else {
            std::snprintf(addr, sizeof(addr), "198.51.100.%d:%d", 1 + i, 12200 + i);
        }
        expectedIps.emplace_back(addr);

        char row[256];
        std::snprintf(
            row, sizeof(row),
            "%3d %5d %4d Player_%02d_Long  %7d %-38s %5d %5d\n",
            i, i * 2, 20 + i, i, 50, addr, 10000 + i, 25000);
        payload += row;
    }
    payload += "\n";

    CHECK(payload.size() > 5000);
    CHECK(payload.size() > MAXPRINTMSG);

    std::vector<byte> data(payload.begin(), payload.end());
    msg_t msg = MakeOobMsg(data);
    char serverMessage[MAX_STRING_TOKENS] = {};
    std::vector<std::string> chunks;
    std::string combined;

    CL_ProcessConnectionlessPrint(
        &msg, serverMessage, sizeof(serverMessage),
        [&](const char *chunk) {
            chunks.emplace_back(chunk);
            combined += chunk;
        });

    CHECK(chunks.size() >= 3);
    for (const std::string &chunk : chunks) {
        CHECK(chunk.size() <= MAX_STRING_CHARS - 1);
        CHECK(chunk.size() < MAXPRINTMSG);
        CHECK(!chunk.empty() && chunk.back() == '\n');
    }
    CHECK(combined == payload);
    for (const std::string &ip : expectedIps) {
        CHECK(combined.find(ip) != std::string::npos);
    }
    CHECK(std::strlen(serverMessage) == sizeof(serverMessage) - 1);
    CHECK(std::memcmp(serverMessage, payload.data(), sizeof(serverMessage) - 1) == 0);
}

static void TestLargeVanillaPayload()
{
    std::string payload;
    for (int i = 0; i < 300; ++i) {
        char line[128];
        std::snprintf(line, sizeof(line), "%3d 192.0.2.%d:%d player_entry_%03d\n",
                      i, (i % 250) + 1, 12000 + i, i);
        payload += line;
    }
    CHECK(payload.size() > BIG_INFO_STRING);

    std::vector<byte> data(payload.begin(), payload.end());
    msg_t msg = MakeOobMsg(data);
    char serverMessage[128] = {};
    std::string combined;

    CL_ProcessConnectionlessPrint(
        &msg, serverMessage, sizeof(serverMessage),
        [&](const char *chunk) {
            CHECK(std::strlen(chunk) <= MAX_STRING_CHARS - 1);
            combined += chunk;
        });

    CHECK(combined == payload);
    CHECK(std::strlen(serverMessage) == sizeof(serverMessage) - 1);
    CHECK(std::memcmp(serverMessage, payload.data(), sizeof(serverMessage) - 1) == 0);
}

static void TestSingleLongLineWithoutNewlines()
{
    const std::string payload(MAX_STRING_CHARS + 500, 'X');
    std::vector<byte> data(payload.begin(), payload.end());
    msg_t msg = MakeOobMsg(data);
    std::vector<std::string> chunks;
    std::string combined;

    CL_ProcessConnectionlessPrint(
        &msg, nullptr, 0,
        [&](const char *chunk) {
            chunks.emplace_back(chunk);
            combined += chunk;
        });

    CHECK(chunks.size() == 2);
    CHECK(chunks[0].size() == MAX_STRING_CHARS - 1);
    CHECK(chunks[1].size() == payload.size() - (MAX_STRING_CHARS - 1));
    CHECK(combined == payload);
}

static void TestNewlineAtExactChunkBoundary()
{
    const std::string payload = "abcd\nefgh\nij";
    std::vector<byte> data(payload.begin(), payload.end());
    msg_t msg = MakeOobMsg(data);
    std::vector<std::string> chunks;
    std::string combined;

    CL_ProcessConnectionlessPrint(
        &msg, nullptr, 0,
        [&](const char *chunk) {
            chunks.emplace_back(chunk);
            combined += chunk;
        },
        5);

    CHECK(chunks.size() == 3);
    CHECK(chunks[0] == "abcd\n");
    CHECK(chunks[1] == "efgh\n");
    CHECK(chunks[2] == "ij");
    CHECK(combined == payload);
}

static void TestEmbeddedNulStopsPayload()
{
    const std::string before = "visible line\n";
    const std::string after = "should be ignored\n";
    std::vector<byte> data(before.begin(), before.end());
    data.push_back(0);
    data.insert(data.end(), after.begin(), after.end());

    msg_t msg = MakeOobMsg(data);
    char serverMessage[64] = {};
    std::string combined;

    CL_ProcessConnectionlessPrint(
        &msg, serverMessage, sizeof(serverMessage),
        [&](const char *chunk) { combined += chunk; });

    CHECK(combined == before);
    CHECK(serverMessage == before);
}

static void TestSanitizationAndHighBitBytes()
{
    std::vector<byte> data = {'1', '0', '0', '%', 's', ' ', 0x80, 0xFE, 0xFF, '\n'};
    std::string expected = {'1', '0', '0', '.', 's', ' ',
                            static_cast<char>(0x80), static_cast<char>(0xFE),
                            static_cast<char>(0xFF), '\n'};
    msg_t msg = MakeOobMsg(data);
    char serverMessage[64] = {};
    std::string combined;

    CL_ProcessConnectionlessPrint(
        &msg, serverMessage, sizeof(serverMessage),
        [&](const char *chunk) { combined += chunk; });

    CHECK(combined == expected);
    CHECK(std::strcmp(serverMessage, expected.c_str()) == 0);
}

static void TestNonZeroReadCount()
{
    const std::string prefix = "\xff\xff\xff\xff\x01print\n";
    const std::string body = "player list starts here\n";
    std::vector<byte> data(prefix.begin(), prefix.end());
    data.insert(data.end(), body.begin(), body.end());

    msg_t msg = MakeOobMsg(data, prefix.size());
    char serverMessage[64] = {};
    std::string combined;

    CL_ProcessConnectionlessPrint(
        &msg, serverMessage, sizeof(serverMessage),
        [&](const char *chunk) { combined += chunk; });

    CHECK(combined == body);
    CHECK(serverMessage == body);
}

int main()
{
    TestEmptyAndExhausted();
    TestShortMessage();
    TestSixtyFourPlayerRconStatus();
    TestLargeVanillaPayload();
    TestSingleLongLineWithoutNewlines();
    TestNewlineAtExactChunkBoundary();
    TestEmbeddedNulStopsPayload();
    TestSanitizationAndHighBitBytes();
    TestNonZeroReadCount();
    return 0;
}
