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

/* Include the implementation to exercise its private query parser. */
#include "../code/gamespy/sv_gqueryreporting.c"

static int TestSecureLength(struct qr_implementation_s *record, size_t tokenLength)
{
    char               query[INBUF_LEN];
    struct sockaddr_in sender     = {0};
    const char         prefix[]   = "\\secure\\";
    int                previousId = record->queryid;

    memcpy(query, prefix, sizeof(prefix) - 1);
    memset(query + sizeof(prefix) - 1, 'A', tokenLength);
    query[sizeof(prefix) - 1 + tokenLength] = '\0';

    qr_parse_query(record, query, (int)strlen(query), (struct sockaddr *)&sender);
    return record->queryid == previousId + 1 && record->packetnumber == (tokenLength <= 128 ? 1 : 0);
}

int main(void)
{
    struct qr_implementation_s record = {0};

    record.querysock = INVALID_SOCKET;
    strcpy(record.secret_key, "test");

    return TestSecureLength(&record, 127) && TestSecureLength(&record, 128) && TestSecureLength(&record, 129) ? 0 : 1;
}
