/*
===========================================================================
Copyright (C) 2026 the OpenMoHAA team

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

// Added in OPM
//  Exercise the real server checksum and VoIP packet parsing code.
//  These flags are absent from the optional VoIP build; their values are
//  irrelevant to the malformed-length path under test.
#define VOIP_DIRECT  1
#define VOIP_SPATIAL 2
#include "../code/server/sv_client.c"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition)                                            \
    do {                                                            \
        if (!(condition)) {                                         \
            fprintf(stderr, "Line %d: %s\n", __LINE__, #condition); \
            exit(EXIT_FAILURE);                                     \
        }                                                           \
    } while (0)

serverStatic_t svs;
static cvar_t  voip;
cvar_t        *sv_voip = &voip;

static const char *args[] = {"cp", "3", "4", "5", "6"};
static int         argCount;
static int         argReads;
static int         packetSize;
static int         dataReads;

int Cmd_Argc(void)
{
    return argCount;
}

char *Cmd_Argv(int arg)
{
    CHECK(arg >= 0 && arg < (int)ARRAY_LEN(args));
    argReads++;
    return (char *)args[arg];
}

int MSG_ReadByte(msg_t *msg)
{
    msg->readcount++;
    return 0;
}

int MSG_ReadLong(msg_t *msg)
{
    msg->readcount += 4;
    return 0;
}

int MSG_ReadShort(msg_t *msg)
{
    msg->readcount += 2;
    return packetSize;
}

void MSG_ReadData(msg_t *msg, void *data, int len)
{
    CHECK(len >= 0 && len <= 4000);
    CHECK(++dataReads <= 8);
    memset(data, 0, len);
    msg->readcount += len;
}

qboolean Com_IsVoipTarget(uint8_t *targets, int size, int clientNum)
{
    return qfalse;
}

void QDECL Com_Printf(const char *fmt, ...) {}

void *Z_Malloc(int size)
{
    CHECK(0);
    return NULL;
}

static void TestClientPakChecksums(void)
{
    int checksums[5] = {-7, -7, -7, -7, -7};
    int pakCount     = -7;

    argCount = 0;
    argReads = 0;
    CHECK(!SV_ReadClientPakChecksums(checksums + 1, 3, &pakCount));
    CHECK(argReads == 0 && pakCount == -7 && checksums[0] == -7);

    argCount = 1; // "cp" without its final checksum.
    CHECK(!SV_ReadClientPakChecksums(checksums + 1, 3, &pakCount));
    CHECK(argReads == 0 && pakCount == -7 && checksums[1] == -7);

    argCount = 2; // The final checksum alone is permitted.
    CHECK(SV_ReadClientPakChecksums(checksums + 1, 3, &pakCount));
    CHECK(pakCount == 0 && checksums[1] == 3 && checksums[2] == -7);

    argCount = 4; // Two pak checksums and the final checksum.
    CHECK(SV_ReadClientPakChecksums(checksums + 1, 3, &pakCount));
    CHECK(pakCount == 2 && checksums[1] == 3 && checksums[2] == 4 && checksums[3] == 5);
    CHECK(checksums[0] == -7 && checksums[4] == -7);

    argCount = 5; // More tokens than the destination can hold.
    argReads = 0;
    CHECK(!SV_ReadClientPakChecksums(checksums + 1, 3, &pakCount));
    CHECK(argReads == 0 && checksums[0] == -7 && checksums[4] == -7);
}

static void TestVoipPacketLengths(void)
{
    client_t client   = {0};
    msg_t    msg      = {0};
    byte     data[64] = {0};

    svs.clients = &client;
    msg.data    = data;
    msg.cursize = sizeof(data);
    packetSize  = -1;
    dataReads   = 0;
    SV_UserVoip(&client, &msg, qtrue);
    CHECK(dataReads == 1);              // The recipient bitmap is the only data read.
    CHECK(msg.readcount > msg.cursize); // Abort the enclosing packet parser too.

    msg.readcount = 0;
    packetSize    = -32768;
    dataReads     = 0;
    SV_UserVoip(&client, &msg, qtrue);
    CHECK(dataReads == 1 && msg.readcount > msg.cursize);

    msg.readcount = 0;
    packetSize    = 1;
    dataReads     = 0;
    SV_UserVoip(&client, &msg, qtrue);
    CHECK(dataReads == 2 && msg.readcount <= msg.cursize);
}

int main(void)
{
    TestClientPakChecksums();
    TestVoipPacketLengths();
    return EXIT_SUCCESS;
}
