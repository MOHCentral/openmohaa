#include "server.h"

#define PURE_MOVE_GRACE_MSEC 5000

void SV_ResetPureClient( client_t *client ) {
	client->pureAuthentic = 0;
	client->gotCP = qfalse;
	client->pureCheckStartTime = -1;
}

static qboolean IsAAPureMultiplayer( void ) {
	return sv_pure->integer && com_target_game->integer == TG_MOH
		&& g_gametype->integer > GT_SINGLE_PLAYER;
}

qboolean SV_ShouldRejectPureJoin( const char *clientVersion ) {
	// Retail AA omits version and can stall before the first move starts the
	// checksum timer. All OpenMoHAA releases with pure support send version.
	// Require it for this join only. It never substitutes for PK3 validation.
	return IsAAPureMultiplayer() && !com_target_demo->integer && !*clientVersion;
}

qboolean SV_AAPureClientNeedsCheck( const client_t *client ) {
	return IsAAPureMultiplayer() && client->netchan.remoteAddress.type != NA_BOT && !client->pureAuthentic;
}

qboolean SV_ShouldResendGameState( const client_t *client, int serverId ) {
	if ( client->state == CS_ACTIVE || client->messageAcknowledge <= client->gamestateMessageNum ) {
		return qfalse;
	}

	// Ignore movement from before a restart unless the replacement gamestate
	// is still needed. Sending it moves a client from connected to primed.
	if ( serverId >= sv.restartedServerId && serverId < sv.serverId ) {
		return client->state == CS_CONNECTED || ( client->state == CS_PRIMED && SV_AAPureClientNeedsCheck( client ) );
	}
	return qtrue;
}

qboolean SV_PureClientMoveTimedOut( client_t *client ) {
	if ( !SV_AAPureClientNeedsCheck( client ) || client->state != CS_PRIMED
		|| client->gotCP || client->serverIdAcknowledge != sv.serverId
		|| client->messageAcknowledge < client->gamestateMessageNum
		|| *client->downloadName || strstr( client->lastClientCommandString, "nextdl" ) ) {
		return qfalse;
	}

	// Slow loading and downloads don't start the grace period. A move for
	// the current gamestate is the first sign the client is trying to enter.
	if ( client->pureCheckStartTime < 0 || svs.time < client->pureCheckStartTime ) {
		client->pureCheckStartTime = svs.time;
	}
	return svs.time - client->pureCheckStartTime >= PURE_MOVE_GRACE_MSEC;
}
