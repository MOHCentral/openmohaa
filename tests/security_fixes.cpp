#include "../code/client/cl_connectionless_security.h"
#include "../code/client/cl_loading_mapname.h"
#include "../code/fgame/chat_format.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#define CHECK(condition) do { \
    if (!(condition)) { \
        std::fprintf(stderr, "Check failed at line %d: %s\n", __LINE__, #condition); \
        std::abort(); \
    } \
} while (false)

// Test address equivalence without starting the networking subsystem.
extern "C" qboolean NET_CompareBaseAdr(netadr_t a, netadr_t b)
{
    return a.type == NA_IP && b.type == NA_IP &&
           std::memcmp(a.ip, b.ip, sizeof(a.ip)) == 0 ? qtrue : qfalse;
}

extern "C" qboolean NET_CompareAdr(netadr_t a, netadr_t b)
{
    return NET_CompareBaseAdr(a, b) && a.port == b.port ? qtrue : qfalse;
}

static netadr_t Address(unsigned char lastOctet, unsigned short port)
{
    netadr_t address = {};
    address.type = NA_IP;
    address.ip[0] = 192;
    address.ip[1] = 0;
    address.ip[2] = 2;
    address.ip[3] = lastOctet;
    address.port = port;
    return address;
}

static void TestLoadingMapName()
{
    char buffer[256] = {};
    CHECK(CL_CopyLoadingMapName(buffer, sizeof(buffer), "obj/mp_berlin_tow"));
    CHECK(std::strcmp(buffer, "obj/mp_berlin_tow") == 0);

    const std::string longest(255, 'm');
    CHECK(CL_CopyLoadingMapName(buffer, sizeof(buffer), longest.c_str()));
    CHECK(std::strcmp(buffer, longest.c_str()) == 0);

    const std::string tooLong(256, 'x');
    CHECK(!CL_CopyLoadingMapName(buffer, sizeof(buffer), tooLong.c_str()));
    CHECK(std::strcmp(buffer, longest.c_str()) == 0);
    CHECK(!CL_CopyLoadingMapName(buffer, sizeof(buffer), ""));
    CHECK(!CL_CopyLoadingMapName(buffer, sizeof(buffer), nullptr));
}

static void TestChatFormatting()
{
    char text[152] = {};
    G_FormatChatText(text, sizeof(text), "Player", "hello", nullptr, false, false);
    CHECK(std::strcmp(text, "Player: hello\n") == 0);
    G_FormatChatText(text, sizeof(text), "Player", "\"hello world\"", nullptr, true, false);
    CHECK(std::strcmp(text, "(Player): hello world\n") == 0);
    G_FormatChatText(text, sizeof(text), "Player", "go", "say", false, true);
    CHECK(std::strcmp(text, "Player: say go\n") == 0);

    // This exceeds the old 2048-byte destination once the player prefix is added.
    const std::string longMessage(2047, 'A');
    G_FormatChatText(text, sizeof(text), "Player", longMessage.c_str(), nullptr, false, false);
    CHECK(std::strlen(text) == 151);
    CHECK(std::strncmp(text, "Player: ", 8) == 0);
    CHECK(text[150] == '\n' && text[151] == '\0');

    G_FormatChatText(text, sizeof(text), "Player", "\"", nullptr, false, false);
    CHECK(std::strcmp(text, "Player: \n") == 0);

    struct {
        char text[8];
        char guard[4];
    } small = {{}, {'G', 'U', 'A', 'R'}};
    G_FormatChatText(small.text, sizeof(small.text), "Long player name", longMessage.c_str(),
                     nullptr, false, false);
    CHECK(small.text[6] == '\n' && small.text[7] == '\0');
    CHECK(std::memcmp(small.guard, "GUAR", sizeof(small.guard)) == 0);
}

static void TestConnectionlessSenders()
{
    const netadr_t server = Address(10, 12203);
    const netadr_t sameHostNewPort = Address(10, 12204);
    const netadr_t unrelated = Address(11, 12203);

    CHECK(CL_AcceptChallengeResponse(CA_CONNECTING, server, server));
    CHECK(CL_AcceptChallengeResponse(CA_CONNECTING, sameHostNewPort, server));
    CHECK(!CL_AcceptChallengeResponse(CA_CONNECTING, unrelated, server));
    CHECK(!CL_AcceptChallengeResponse(CA_ACTIVE, server, server));

    CHECK(CL_AcceptKeyRequest(CA_CONNECTING, server, server));
    CHECK(!CL_AcceptKeyRequest(CA_CONNECTING, sameHostNewPort, server));
    CHECK(!CL_AcceptKeyRequest(CA_CONNECTING, unrelated, server));
    CHECK(!CL_AcceptKeyRequest(CA_ACTIVE, server, server));

    CHECK(CL_AcceptDropError(CA_CHALLENGING, server, server, {}));
    CHECK(!CL_AcceptDropError(CA_CHALLENGING, sameHostNewPort, server, {}));
    CHECK(!CL_AcceptDropError(CA_CHALLENGING, unrelated, server, {}));
    CHECK(CL_AcceptDropError(CA_ACTIVE, server, server, server));
    CHECK(CL_AcceptDropError(CA_ACTIVE, sameHostNewPort, server, sameHostNewPort));
    CHECK(!CL_AcceptDropError(CA_ACTIVE, unrelated, server, server));
    CHECK(!CL_AcceptDropError(CA_DISCONNECTED, server, server, server));
    CHECK(CL_AcceptVersionError(CA_CHALLENGING, server, server));
    CHECK(!CL_AcceptVersionError(CA_CHALLENGING, unrelated, server));
    CHECK(!CL_AcceptVersionError(CA_ACTIVE, server, server));
}

int main()
{
    TestLoadingMapName();
    TestChatFormatting();
    TestConnectionlessSenders();
}
