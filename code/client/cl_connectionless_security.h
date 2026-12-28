/* Validate the sender before a connectionless packet changes connection state. */
#pragma once

#include "../qcommon/qcommon.h"

inline bool CL_AcceptChallengeResponse(connstate_t state, netadr_t from, netadr_t server)
{
    // A proxy may answer from another port on the same host.
    return (state == CA_CONNECTING || state == CA_AUTHORIZING)
        && NET_CompareBaseAdr(from, server);
}

inline bool CL_AcceptKeyRequest(connstate_t state, netadr_t from, netadr_t server)
{
    return (state == CA_CONNECTING || state == CA_AUTHORIZING)
        && NET_CompareAdr(from, server);
}

inline bool CL_AcceptDropError(
    connstate_t state, netadr_t from, netadr_t server, netadr_t connectedServer)
{
    if (state >= CA_CONNECTED && state <= CA_ACTIVE) {
        // Kicks during a game are sent out of band by the current server.
        return NET_CompareAdr(from, connectedServer);
    }

    return (state == CA_CONNECTING || state == CA_AUTHORIZING || state == CA_CHALLENGING)
        && NET_CompareAdr(from, server);
}

inline bool CL_AcceptVersionError(connstate_t state, netadr_t from, netadr_t server)
{
    return (state == CA_CONNECTING || state == CA_AUTHORIZING || state == CA_CHALLENGING)
        && NET_CompareAdr(from, server);
}
