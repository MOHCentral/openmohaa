#include "../code/server/server.h"

#define CHECK(condition)                                                        \
	do {                                                                    \
		if (!(condition)) {                                             \
			fprintf(stderr, "Line %d: %s\n", __LINE__, #condition);    \
			exit(EXIT_FAILURE);                                     \
		}                                                               \
	} while (0)

serverStatic_t svs;
server_t sv;
static cvar_t pure, game, gametype, demo;
cvar_t *sv_pure = &pure;
cvar_t *com_target_game = &game;
cvar_t *com_target_demo = &demo;
cvar_t *g_gametype = &gametype;

static client_t candidate;

static void SetUp(void) {
	memset(&candidate, 0, sizeof(candidate));
	SV_ResetPureClient(&candidate);
	candidate.state = CS_PRIMED;
	candidate.netchan.remoteAddress.type = NA_IP;
	candidate.gamestateMessageNum = 100;
	candidate.messageAcknowledge = 100;
	candidate.serverIdAcknowledge = 33;
	sv.serverId = 33;
	svs.time = 0;
	pure.integer = 1;
	game.integer = TG_MOH;
	demo.integer = 0;
	gametype.integer = GT_FFA;
}

static void TestPureJoinVersion(void) {
	static const struct {
		int         game, gametype, pure, demo;
		const char *version;
		qboolean    reject;
	} cases[] = {
	    {TG_MOH,   GT_OBJECTIVE,     1, 0, "",            qtrue },
	    {TG_MOH,   GT_FFA,           1, 0, "",            qtrue },
	    {TG_MOH,   GT_FFA,           1, 0, "1.12",        qfalse},
	    {TG_MOH,   GT_FFA,           1, 0, "1.12+0.83.0", qfalse},
	    {TG_MOH,   GT_FFA,           0, 0, "",            qfalse},
	    {TG_MOH,   GT_FFA,           1, 1, "",            qfalse},
	    {TG_MOH,   GT_SINGLE_PLAYER, 1, 0, "",            qfalse},
	    {TG_MOHTA, GT_FFA,           1, 0, "",            qfalse},
	    {TG_MOHTT, GT_FFA,           1, 0, "",            qfalse},
	};

	size_t i;

	for (i = 0; i < ARRAY_LEN(cases); i++) {
		game.integer     = cases[i].game;
		gametype.integer = cases[i].gametype;
		pure.integer     = cases[i].pure;
		demo.integer     = cases[i].demo;
		CHECK(SV_ShouldRejectPureJoin(cases[i].version) == cases[i].reject);
	}
}

static void TestMissingChecksums(void) {
	SetUp();

	// A client can take a long time to load before its first move.
	svs.time = 300000;
	CHECK(!SV_PureClientMoveTimedOut(&candidate));
	svs.time += 4999;
	CHECK(!SV_PureClientMoveTimedOut(&candidate));
	svs.time++;
	CHECK(SV_PureClientMoveTimedOut(&candidate));

	candidate.gotCP = qtrue;
	CHECK(!SV_PureClientMoveTimedOut(&candidate));
	CHECK(SV_AAPureClientNeedsCheck(&candidate));
	candidate.pureAuthentic = 1;
	CHECK(!SV_PureClientMoveTimedOut(&candidate));
	CHECK(!SV_AAPureClientNeedsCheck(&candidate));
}

static void TestDownloadAndNewGamestate(void) {
	SetUp();
	CHECK(!SV_PureClientMoveTimedOut(&candidate));
	svs.time = 20000;

	strcpy(candidate.downloadName, "main/test.pk3");
	CHECK(!SV_PureClientMoveTimedOut(&candidate));
	candidate.downloadName[0] = '\0';
	strcpy(candidate.lastClientCommandString, "nextdl 7");
	CHECK(!SV_PureClientMoveTimedOut(&candidate));
	candidate.lastClientCommandString[0] = '\0';

	sv.serverId++;
	CHECK(!SV_PureClientMoveTimedOut(&candidate));
	candidate.serverIdAcknowledge = sv.serverId;
	candidate.messageAcknowledge = candidate.gamestateMessageNum - 1;
	CHECK(!SV_PureClientMoveTimedOut(&candidate));

	SV_ResetPureClient(&candidate);
	candidate.messageAcknowledge = candidate.gamestateMessageNum;
	CHECK(!SV_PureClientMoveTimedOut(&candidate));
	svs.time += 4999;
	CHECK(!SV_PureClientMoveTimedOut(&candidate));
	svs.time++;
	CHECK(SV_PureClientMoveTimedOut(&candidate));
}

static void TestScope(void) {
	SetUp();
	CHECK(!SV_PureClientMoveTimedOut(&candidate));
	svs.time = 20000;

	candidate.state = CS_ACTIVE;
	CHECK(!SV_PureClientMoveTimedOut(&candidate));
	CHECK(SV_AAPureClientNeedsCheck(&candidate));
	candidate.state = CS_CONNECTED;
	CHECK(!SV_PureClientMoveTimedOut(&candidate));
	CHECK(SV_AAPureClientNeedsCheck(&candidate));
	candidate.state = CS_PRIMED;

	pure.integer = 0;
	CHECK(!SV_PureClientMoveTimedOut(&candidate));
	CHECK(!SV_AAPureClientNeedsCheck(&candidate));
	pure.integer = 1;
	gametype.integer = GT_SINGLE_PLAYER;
	CHECK(!SV_PureClientMoveTimedOut(&candidate));
	CHECK(!SV_AAPureClientNeedsCheck(&candidate));
	gametype.integer = GT_FFA;
	game.integer = TG_MOHTA;
	CHECK(!SV_PureClientMoveTimedOut(&candidate));
	CHECK(!SV_AAPureClientNeedsCheck(&candidate));
	game.integer = TG_MOHTT;
	CHECK(!SV_PureClientMoveTimedOut(&candidate));
	CHECK(!SV_AAPureClientNeedsCheck(&candidate));
	game.integer = TG_MOH;
	candidate.netchan.remoteAddress.type = NA_BOT;
	CHECK(!SV_PureClientMoveTimedOut(&candidate));
	CHECK(!SV_AAPureClientNeedsCheck(&candidate));
}

static void TestLostRestartGameState(void) {
	SetUp();
	sv.restartedServerId = 32;
	CHECK(!SV_ShouldResendGameState(&candidate, 32));
	candidate.messageAcknowledge++;
	CHECK(SV_ShouldResendGameState(&candidate, 32));
	candidate.pureAuthentic = 1;
	CHECK(!SV_ShouldResendGameState(&candidate, 32));
	CHECK(SV_ShouldResendGameState(&candidate, 31));
	candidate.pureAuthentic = 0;
	pure.integer = 0;
	CHECK(!SV_ShouldResendGameState(&candidate, 32));
	candidate.state = CS_CONNECTED;
	CHECK(SV_ShouldResendGameState(&candidate, 32));
	candidate.state = CS_ACTIVE;
	CHECK(!SV_ShouldResendGameState(&candidate, 31));
}

int main(void) {
	TestPureJoinVersion();
	TestLostRestartGameState();
	TestMissingChecksums();
	TestDownloadAndNewGamestate();
	TestScope();
	return EXIT_SUCCESS;
}
