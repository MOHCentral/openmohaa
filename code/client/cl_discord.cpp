/*
===========================================================================
Copyright (C) 2024-2026 the OpenMoHAA team

This file is part of OpenMoHAA source code.

OpenMoHAA source code is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the License,
or (at your option) any later version.

OpenMoHAA source code is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with OpenMoHAA source code; if not, write to the Free Software
Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
===========================================================================
*/

// cl_discord.cpp -- Discord Rich Presence integration

#include "client.h"
#include "cl_discord.h"
#include "cl_discord_security.h"

#ifdef USE_DISCORD_RPC
#include "../thirdparty/discord-rpc/include/discord_rpc.h"
#include <cstring>
#include <ctime>

// Discord Application ID
#define DISCORD_APP_ID "1449151797166870722"

// Default CDN base URL for map thumbnails and badge icon
#define DISCORD_DEFAULT_CDN_URL "https://storage.moh-db.com/discord"

// Update interval in milliseconds (don't spam Discord API)
#define DISCORD_UPDATE_INTERVAL 5000

// Pending join requests and invites expire after 60 seconds
#define DISCORD_PENDING_TIMEOUT_MS 60000

static cvar_t     *cl_discordRichPresence    = NULL;
static cvar_t     *cl_discordAllowJoin       = NULL;
static cvar_t     *cl_discordCdnUrl          = NULL;
static qboolean    discord_initialized       = qfalse;
static qboolean    discord_commandsRegistered = qfalse;
static int64_t     discord_startTime         = 0;
static int         discord_lastUpdateTime    = 0;
static connstate_t discord_lastState         = CA_UNINITIALIZED;
static char        discord_lastMapName[MAX_QPATH] = {0};
static int         discord_lastAllowJoin     = 0;
static char        discord_lastCdnUrl[256]   = {0};

static char discord_pendingRequestUserId[64]   = {0};
static char discord_pendingRequestDisplay[128] = {0};
static int  discord_pendingRequestTime         = 0;

static char discord_pendingJoinAddr[128] = {0};
static int  discord_pendingJoinTime      = 0;

/*
====================
CL_DiscordGetConfigString

Safely read a configstring entry with bounds checks
====================
*/
static const char *CL_DiscordGetConfigString(int index)
{
    int offset;

    if (index < 0 || index >= MAX_CONFIGSTRINGS) {
        return NULL;
    }

    offset = cl.gameState.stringOffsets[index];
    if (offset <= 0 || offset >= MAX_GAMESTATE_CHARS) {
        return NULL;
    }

    return cl.gameState.stringData + offset;
}

/*
====================
CL_DiscordClearPendingRequest
====================
*/
static void CL_DiscordClearPendingRequest(qboolean sendIgnore)
{
    if (discord_pendingRequestUserId[0] && sendIgnore && discord_initialized) {
        Discord_Respond(discord_pendingRequestUserId, DISCORD_REPLY_IGNORE);
    }

    discord_pendingRequestUserId[0]  = '\0';
    discord_pendingRequestDisplay[0] = '\0';
    discord_pendingRequestTime       = 0;
}

/*
====================
CL_DiscordClearPendingJoin
====================
*/
static void CL_DiscordClearPendingJoin(void)
{
    discord_pendingJoinAddr[0] = '\0';
    discord_pendingJoinTime    = 0;
}

/*
====================
Discord_HandleReady
====================
*/
static void Discord_HandleReady(const DiscordUser *user)
{
    char displayName[128];

    if (!user) {
        Com_Printf("Discord: Connected\n");
        return;
    }

    CL_DiscordFormatUserDisplay(user->username, user->discriminator, displayName, sizeof(displayName));
    Com_Printf("Discord: Connected as %s\n", displayName);
}

/*
====================
Discord_HandleDisconnected
====================
*/
static void Discord_HandleDisconnected(int errorCode, const char *message)
{
    char cleanMessage[128];

    CL_DiscordSanitizeText(message, cleanMessage, sizeof(cleanMessage));
    Com_Printf("Discord: Disconnected (%d: %s)\n", errorCode, cleanMessage[0] ? cleanMessage : "unknown");
}

/*
====================
Discord_HandleError
====================
*/
static void Discord_HandleError(int errorCode, const char *message)
{
    char cleanMessage[128];

    CL_DiscordSanitizeText(message, cleanMessage, sizeof(cleanMessage));
    Com_Printf("Discord: Error (%d: %s)\n", errorCode, cleanMessage[0] ? cleanMessage : "unknown");
}

/*
====================
Discord_HandleJoinGame

Queue a validated join invite for explicit confirmation via discord_join
====================
*/
static void Discord_HandleJoinGame(const char *joinSecret)
{
    char validatedAddr[128];

    if (!cl_discordAllowJoin || !cl_discordAllowJoin->integer) {
        Com_Printf("Discord: Ignoring join invite because cl_discordAllowJoin is 0 (set cl_discordAllowJoin 1 to allow).\n");
        return;
    }

    if (!CL_DiscordValidateJoinDestination(joinSecret, validatedAddr, sizeof(validatedAddr))) {
        Com_Printf("Discord: Rejected invalid join destination.\n");
        return;
    }

    Q_strncpyz(discord_pendingJoinAddr, validatedAddr, sizeof(discord_pendingJoinAddr));
    discord_pendingJoinTime = Sys_Milliseconds();

    Com_Printf(
        HUD_MESSAGE_YELLOW
        "Discord: Join invite received for %s. Run 'discord_join' to connect or 'discord_decline' to dismiss.\n",
        discord_pendingJoinAddr
    );
}

/*
====================
Discord_HandleJoinRequest

Reject requests when joining is disabled; otherwise queue for explicit confirmation
====================
*/
static void Discord_HandleJoinRequest(const DiscordUser *request)
{
    if (!request || !request->userId || !request->userId[0]) {
        return;
    }

    if (!cl_discordAllowJoin || !cl_discordAllowJoin->integer) {
        Discord_Respond(request->userId, DISCORD_REPLY_NO);
        return;
    }

    if (discord_pendingRequestUserId[0] && strcmp(discord_pendingRequestUserId, request->userId) != 0) {
        CL_DiscordClearPendingRequest(qtrue);
    }

    Q_strncpyz(discord_pendingRequestUserId, request->userId, sizeof(discord_pendingRequestUserId));
    CL_DiscordFormatUserDisplay(
        request->username, request->discriminator, discord_pendingRequestDisplay, sizeof(discord_pendingRequestDisplay)
    );
    discord_pendingRequestTime = Sys_Milliseconds();

    Com_Printf(
        HUD_MESSAGE_YELLOW
        "Discord: %s wants to join your game. Run 'discord_accept', 'discord_deny', or 'discord_ignore'.\n",
        discord_pendingRequestDisplay
    );
}

/*
====================
CL_DiscordAccept_f
====================
*/
static void CL_DiscordAccept_f(void)
{
    if (!discord_initialized || !discord_pendingRequestUserId[0]) {
        Com_Printf("Discord: No pending join request.\n");
        return;
    }

    if (!cl_discordAllowJoin || !cl_discordAllowJoin->integer) {
        CL_DiscordClearPendingRequest(qtrue);
        Com_Printf("Discord: Joining is disabled (cl_discordAllowJoin is 0).\n");
        return;
    }

    Discord_Respond(discord_pendingRequestUserId, DISCORD_REPLY_YES);
    Com_Printf("Discord: Accepted join request from %s.\n", discord_pendingRequestDisplay);
    CL_DiscordClearPendingRequest(qfalse);
}

/*
====================
CL_DiscordDeny_f
====================
*/
static void CL_DiscordDeny_f(void)
{
    if (!discord_initialized || !discord_pendingRequestUserId[0]) {
        Com_Printf("Discord: No pending join request.\n");
        return;
    }

    Discord_Respond(discord_pendingRequestUserId, DISCORD_REPLY_NO);
    Com_Printf("Discord: Denied join request from %s.\n", discord_pendingRequestDisplay);
    CL_DiscordClearPendingRequest(qfalse);
}

/*
====================
CL_DiscordIgnore_f
====================
*/
static void CL_DiscordIgnore_f(void)
{
    if (!discord_initialized || !discord_pendingRequestUserId[0]) {
        Com_Printf("Discord: No pending join request.\n");
        return;
    }

    Discord_Respond(discord_pendingRequestUserId, DISCORD_REPLY_IGNORE);
    Com_Printf("Discord: Ignored join request from %s.\n", discord_pendingRequestDisplay);
    CL_DiscordClearPendingRequest(qfalse);
}

/*
====================
CL_DiscordJoin_f
====================
*/
static void CL_DiscordJoin_f(void)
{
    char target[128];

    if (!discord_pendingJoinAddr[0]) {
        Com_Printf("Discord: No pending join invite.\n");
        return;
    }

    if (!cl_discordAllowJoin || !cl_discordAllowJoin->integer) {
        CL_DiscordClearPendingJoin();
        Com_Printf("Discord: Joining is disabled (cl_discordAllowJoin is 0).\n");
        return;
    }

    if (!CL_DiscordValidateJoinDestination(discord_pendingJoinAddr, target, sizeof(target))) {
        CL_DiscordClearPendingJoin();
        Com_Printf("Discord: Pending join destination is no longer valid.\n");
        return;
    }

    CL_DiscordClearPendingJoin();
    Com_Printf("Discord: Connecting to %s...\n", target);
    CL_Connect(target, NA_UNSPEC);
}

/*
====================
CL_DiscordDecline_f
====================
*/
static void CL_DiscordDecline_f(void)
{
    if (!discord_pendingJoinAddr[0]) {
        Com_Printf("Discord: No pending join invite.\n");
        return;
    }

    Com_Printf("Discord: Dismissed join invite for %s.\n", discord_pendingJoinAddr);
    CL_DiscordClearPendingJoin();
}

/*
====================
CL_DiscordStatus_f
====================
*/
static void CL_DiscordStatus_f(void)
{
    Com_Printf(
        "Discord RPC: %s (initialized=%d, cl_discordAllowJoin=%d)\n",
        (cl_discordRichPresence && cl_discordRichPresence->integer) ? "enabled" : "disabled",
        discord_initialized ? 1 : 0,
        (cl_discordAllowJoin && cl_discordAllowJoin->integer) ? 1 : 0
    );

    if (discord_pendingRequestUserId[0]) {
        Com_Printf("  Pending join request: %s (discord_accept | discord_deny | discord_ignore)\n", discord_pendingRequestDisplay);
    }
    if (discord_pendingJoinAddr[0]) {
        Com_Printf("  Pending join invite: %s (discord_join | discord_decline)\n", discord_pendingJoinAddr);
    }
}

/*
====================
CL_DiscordStart
====================
*/
static void CL_DiscordStart(void)
{
    DiscordEventHandlers handlers;
    int                  autoRegister;

    memset(&handlers, 0, sizeof(handlers));
    handlers.ready       = Discord_HandleReady;
    handlers.disconnected = Discord_HandleDisconnected;
    handlers.errored     = Discord_HandleError;
    handlers.joinGame    = Discord_HandleJoinGame;
    handlers.joinRequest = Discord_HandleJoinRequest;

    autoRegister = (cl_discordAllowJoin && cl_discordAllowJoin->integer) ? 1 : 0;
    Discord_Initialize(DISCORD_APP_ID, &handlers, autoRegister, NULL);

    discord_initialized    = qtrue;
    discord_startTime      = (int64_t)time(NULL);
    discord_lastUpdateTime = 0;
    discord_lastState      = CA_UNINITIALIZED;
    discord_lastMapName[0] = '\0';
    discord_lastAllowJoin  = autoRegister;
    Q_strncpyz(
        discord_lastCdnUrl,
        (cl_discordCdnUrl && cl_discordCdnUrl->string[0]) ? cl_discordCdnUrl->string : DISCORD_DEFAULT_CDN_URL,
        sizeof(discord_lastCdnUrl)
    );
}

/*
====================
CL_DiscordStop
====================
*/
static void CL_DiscordStop(void)
{
    if (!discord_initialized) {
        CL_DiscordClearPendingJoin();
        return;
    }

    CL_DiscordClearPendingRequest(qtrue);
    CL_DiscordClearPendingJoin();
    Discord_ClearPresence();
    Discord_Shutdown();

    discord_initialized = qfalse;
}

/*
====================
CL_DiscordInit

Initialize Discord Rich Presence
====================
*/
void CL_DiscordInit(void)
{
    cl_discordRichPresence = Cvar_Get("cl_discordRichPresence", "1", CVAR_ARCHIVE);
    cl_discordAllowJoin    = Cvar_Get("cl_discordAllowJoin", "0", CVAR_ARCHIVE);
    cl_discordCdnUrl       = Cvar_Get("cl_discordCdnUrl", DISCORD_DEFAULT_CDN_URL, CVAR_ARCHIVE);

    if (!discord_commandsRegistered) {
        Cmd_AddCommand("discord_accept", CL_DiscordAccept_f);
        Cmd_AddCommand("discord_deny", CL_DiscordDeny_f);
        Cmd_AddCommand("discord_ignore", CL_DiscordIgnore_f);
        Cmd_AddCommand("discord_join", CL_DiscordJoin_f);
        Cmd_AddCommand("discord_decline", CL_DiscordDecline_f);
        Cmd_AddCommand("discord_status", CL_DiscordStatus_f);
        discord_commandsRegistered = qtrue;
    }

    if (!cl_discordRichPresence->integer) {
        Com_Printf("Discord Rich Presence disabled (set cl_discordRichPresence 1 to enable)\n");
        return;
    }

    Com_Printf("----- Discord Rich Presence Initialization -----\n");
    CL_DiscordStart();
    Com_Printf("Discord Rich Presence initialized\n");
}

/*
====================
CL_DiscordUpdatePresence

Update the Discord presence based on current game state
====================
*/
static void CL_DiscordUpdatePresence(void)
{
    DiscordRichPresence presence;
    char                stateBuffer[128];
    char                detailsBuffer[128];
    char                partyIdBuffer[128];
    char                joinSecretBuffer[128];
    char                largeImageBuffer[256];
    char                smallImageBuffer[256];
    char                largeTextBuffer[128];
    char                cdnUrl[256];
    char                mapKey[64];
    char                cleanMapMessage[128];
    const char         *rawMapMessage;
    const char         *serverInfo;

    memset(&presence, 0, sizeof(presence));
    presence.startTimestamp = discord_startTime;

    if (!cl_discordCdnUrl) {
        cl_discordCdnUrl = Cvar_Get("cl_discordCdnUrl", DISCORD_DEFAULT_CDN_URL, CVAR_ARCHIVE);
    }
    if (!CL_DiscordSanitizeCdnUrl(cl_discordCdnUrl->string, cdnUrl, sizeof(cdnUrl))) {
        Q_strncpyz(cdnUrl, DISCORD_DEFAULT_CDN_URL, sizeof(cdnUrl));
    }

    CL_DiscordSanitizeMapKey(cl.mapname, mapKey, sizeof(mapKey));

    rawMapMessage = CL_DiscordGetConfigString(CS_MESSAGE);
    CL_DiscordSanitizeText(rawMapMessage, cleanMapMessage, sizeof(cleanMapMessage));

    Com_sprintf(smallImageBuffer, sizeof(smallImageBuffer), "%s/logo.png", cdnUrl);
    presence.smallImageKey  = smallImageBuffer;
    presence.smallImageText = "OpenMoHAA";

    switch (clc.state) {
    case CA_DISCONNECTED:
    case CA_UNINITIALIZED:
        Q_strncpyz(stateBuffer, "In Main Menu", sizeof(stateBuffer));
        presence.state   = stateBuffer;
        presence.details = "Idle";

        Com_sprintf(largeImageBuffer, sizeof(largeImageBuffer), "%s/maps/default_map.jpg", cdnUrl);
        presence.largeImageKey  = largeImageBuffer;
        presence.largeImageText = "OpenMoHAA";
        break;

    case CA_CONNECTING:
    case CA_CHALLENGING:
    case CA_CONNECTED:
        Q_strncpyz(stateBuffer, "Connecting to server...", sizeof(stateBuffer));
        presence.state   = stateBuffer;
        presence.details = "Multiplayer";

        Com_sprintf(largeImageBuffer, sizeof(largeImageBuffer), "%s/maps/default_map.jpg", cdnUrl);
        presence.largeImageKey  = largeImageBuffer;
        presence.largeImageText = "Connecting...";
        break;

    case CA_LOADING:
    case CA_PRIMED:
        Q_strncpyz(stateBuffer, "Loading...", sizeof(stateBuffer));
        presence.state = stateBuffer;

        if (cleanMapMessage[0]) {
            Com_sprintf(detailsBuffer, sizeof(detailsBuffer), "Map: %s", cleanMapMessage);
            presence.details = detailsBuffer;
        } else if (mapKey[0]) {
            Com_sprintf(detailsBuffer, sizeof(detailsBuffer), "Map: %s", mapKey);
            presence.details = detailsBuffer;
        }

        if (mapKey[0]) {
            Com_sprintf(largeImageBuffer, sizeof(largeImageBuffer), "%s/maps/%s.jpg", cdnUrl, mapKey);
            presence.largeImageKey = largeImageBuffer;
            Q_strncpyz(largeTextBuffer, cleanMapMessage[0] ? cleanMapMessage : mapKey, sizeof(largeTextBuffer));
            presence.largeImageText = largeTextBuffer;
        } else {
            Com_sprintf(largeImageBuffer, sizeof(largeImageBuffer), "%s/maps/default_map.jpg", cdnUrl);
            presence.largeImageKey  = largeImageBuffer;
            presence.largeImageText = "OpenMoHAA";
        }
        break;

    case CA_ACTIVE:
        {
            char     rawHostname[128]   = {0};
            char     cleanHostname[128] = {0};
            int      maxClients         = 0;
            int      numClients         = 0;
            int      i;
            qboolean isDemo;
            qboolean isSinglePlayer;

            serverInfo = CL_DiscordGetConfigString(CS_SERVERINFO);
            if (serverInfo && serverInfo[0]) {
                const char *val;

                // Copy immediately before the next Info_ValueForKey call overwrites static buffers.
                val = Info_ValueForKey(serverInfo, "sv_hostname");
                if (val && val[0]) {
                    Q_strncpyz(rawHostname, val, sizeof(rawHostname));
                }
                CL_DiscordSanitizeText(rawHostname, cleanHostname, sizeof(cleanHostname));

                val = Info_ValueForKey(serverInfo, "sv_maxclients");
                if (!val || !val[0]) {
                    val = Info_ValueForKey(serverInfo, "maxclients");
                }
                if (val && val[0]) {
                    maxClients = atoi(val);
                    if (maxClients < 0) {
                        maxClients = 0;
                    } else if (maxClients > MAX_CLIENTS) {
                        maxClients = MAX_CLIENTS;
                    }
                }
            }

            isDemo = clc.demoplaying ? qtrue : qfalse;
            isSinglePlayer =
                ((cg_gametype && cg_gametype->integer == 0)
                 || (maxClients <= 1 && clc.serverAddress.type == NA_LOOPBACK))
                    ? qtrue
                    : qfalse;

            if (isDemo) {
                Q_strncpyz(detailsBuffer, "Watching Demo", sizeof(detailsBuffer));
            } else if (isSinglePlayer) {
                Q_strncpyz(detailsBuffer, "Single-Player", sizeof(detailsBuffer));
            } else if (cleanHostname[0]) {
                Q_strncpyz(detailsBuffer, cleanHostname, sizeof(detailsBuffer));
            } else {
                Q_strncpyz(detailsBuffer, "Multiplayer", sizeof(detailsBuffer));
            }
            presence.details = detailsBuffer;

            if (cleanMapMessage[0]) {
                Q_strncpyz(stateBuffer, cleanMapMessage, sizeof(stateBuffer));
            } else if (mapKey[0]) {
                Q_strncpyz(stateBuffer, mapKey, sizeof(stateBuffer));
            } else {
                Q_strncpyz(stateBuffer, "In Game", sizeof(stateBuffer));
            }
            presence.state = stateBuffer;

            if (mapKey[0]) {
                Com_sprintf(largeImageBuffer, sizeof(largeImageBuffer), "%s/maps/%s.jpg", cdnUrl, mapKey);
                presence.largeImageKey = largeImageBuffer;
                Q_strncpyz(largeTextBuffer, cleanMapMessage[0] ? cleanMapMessage : mapKey, sizeof(largeTextBuffer));
                presence.largeImageText = largeTextBuffer;
            } else {
                Com_sprintf(largeImageBuffer, sizeof(largeImageBuffer), "%s/maps/default_map.jpg", cdnUrl);
                presence.largeImageKey  = largeImageBuffer;
                presence.largeImageText = "OpenMoHAA";
            }

            if (!isDemo && !isSinglePlayer && maxClients > 0) {
                for (i = 0; i < MAX_CLIENTS; i++) {
                    const char *playerInfo = CL_DiscordGetConfigString(CS_PLAYERS + i);
                    if (playerInfo && playerInfo[0]) {
                        numClients++;
                    }
                }

                if (numClients < 1) {
                    numClients = 1;
                } else if (numClients > maxClients) {
                    numClients = maxClients;
                }

                presence.partySize = numClients;
                presence.partyMax  = maxClients;
            }

            if (!isDemo && !isSinglePlayer && clc.serverAddress.type != NA_LOOPBACK
                && clc.serverAddress.type != NA_BAD && cl_discordAllowJoin && cl_discordAllowJoin->integer) {
                const char *serverAddrStr = NET_AdrToStringwPort(clc.serverAddress);
                if (CL_DiscordValidateJoinDestination(serverAddrStr, joinSecretBuffer, sizeof(joinSecretBuffer))) {
                    Com_sprintf(partyIdBuffer, sizeof(partyIdBuffer), "party_%s", joinSecretBuffer);
                    presence.partyId      = partyIdBuffer;
                    presence.joinSecret   = joinSecretBuffer;
                    presence.partyPrivacy = DISCORD_PARTY_PRIVATE;
                    presence.instance     = 1;
                }
            }
        }
        break;

    case CA_CINEMATIC:
        Q_strncpyz(stateBuffer, "Watching Cinematic", sizeof(stateBuffer));
        presence.state   = stateBuffer;
        presence.details = "Cutscene";

        Com_sprintf(largeImageBuffer, sizeof(largeImageBuffer), "%s/maps/default_map.jpg", cdnUrl);
        presence.largeImageKey  = largeImageBuffer;
        presence.largeImageText = "Cutscene";
        break;

    default:
        Q_strncpyz(stateBuffer, "In Game", sizeof(stateBuffer));
        presence.state = stateBuffer;

        Com_sprintf(largeImageBuffer, sizeof(largeImageBuffer), "%s/maps/default_map.jpg", cdnUrl);
        presence.largeImageKey  = largeImageBuffer;
        presence.largeImageText = "OpenMoHAA";
        break;
    }

    Discord_UpdatePresence(&presence);
}

/*
====================
CL_DiscordUpdate

Update Discord Rich Presence - called every frame
====================
*/
void CL_DiscordUpdate(void)
{
    int         currentTime;
    int         allowJoin;
    const char *currentCdnUrl;
    qboolean    stateChanged;

    if (!cl_discordRichPresence) {
        cl_discordRichPresence = Cvar_Get("cl_discordRichPresence", "1", CVAR_ARCHIVE);
    }
    if (!cl_discordAllowJoin) {
        cl_discordAllowJoin = Cvar_Get("cl_discordAllowJoin", "0", CVAR_ARCHIVE);
    }
    if (!cl_discordCdnUrl) {
        cl_discordCdnUrl = Cvar_Get("cl_discordCdnUrl", DISCORD_DEFAULT_CDN_URL, CVAR_ARCHIVE);
    }

    if (cl_discordRichPresence->integer && !discord_initialized) {
        CL_DiscordStart();
        Com_Printf("Discord Rich Presence enabled\n");
    } else if (!cl_discordRichPresence->integer && discord_initialized) {
        CL_DiscordStop();
        Com_Printf("Discord Rich Presence disabled\n");
        return;
    }

    if (!discord_initialized) {
        return;
    }

    currentTime = Sys_Milliseconds();
    allowJoin   = cl_discordAllowJoin->integer ? 1 : 0;

    if (discord_lastAllowJoin && !allowJoin) {
        CL_DiscordClearPendingRequest(qtrue);
        CL_DiscordClearPendingJoin();
    }

    if (discord_pendingRequestUserId[0] && (currentTime - discord_pendingRequestTime) >= DISCORD_PENDING_TIMEOUT_MS) {
        Com_Printf("Discord: Join request from %s timed out.\n", discord_pendingRequestDisplay);
        CL_DiscordClearPendingRequest(qtrue);
    }

    if (discord_pendingJoinAddr[0] && (currentTime - discord_pendingJoinTime) >= DISCORD_PENDING_TIMEOUT_MS) {
        Com_Printf("Discord: Join invite for %s expired.\n", discord_pendingJoinAddr);
        CL_DiscordClearPendingJoin();
    }

    Discord_RunCallbacks();

    currentCdnUrl = cl_discordCdnUrl->string ? cl_discordCdnUrl->string : "";
    stateChanged  = (clc.state != discord_lastState) || (Q_stricmp(cl.mapname, discord_lastMapName) != 0)
                 || (allowJoin != discord_lastAllowJoin) || (strcmp(currentCdnUrl, discord_lastCdnUrl) != 0);

    if (stateChanged || (currentTime - discord_lastUpdateTime) >= DISCORD_UPDATE_INTERVAL) {
        CL_DiscordUpdatePresence();

        discord_lastState = clc.state;
        Q_strncpyz(discord_lastMapName, cl.mapname, sizeof(discord_lastMapName));
        discord_lastAllowJoin  = allowJoin;
        Q_strncpyz(discord_lastCdnUrl, currentCdnUrl, sizeof(discord_lastCdnUrl));
        discord_lastUpdateTime = currentTime;
    }
}

/*
====================
CL_DiscordShutdown

Shutdown Discord Rich Presence
====================
*/
void CL_DiscordShutdown(void)
{
    if (discord_initialized) {
        Com_Printf("Discord Rich Presence shutting down...\n");
        CL_DiscordStop();
    } else {
        CL_DiscordClearPendingJoin();
    }

    if (discord_commandsRegistered) {
        Cmd_RemoveCommand("discord_accept");
        Cmd_RemoveCommand("discord_deny");
        Cmd_RemoveCommand("discord_ignore");
        Cmd_RemoveCommand("discord_join");
        Cmd_RemoveCommand("discord_decline");
        Cmd_RemoveCommand("discord_status");
        discord_commandsRegistered = qfalse;
    }
}

#else // USE_DISCORD_RPC not defined

// Stub implementations when Discord RPC is disabled
void CL_DiscordInit(void) {}
void CL_DiscordUpdate(void) {}
void CL_DiscordShutdown(void) {}

#endif // USE_DISCORD_RPC
