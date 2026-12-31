#ifndef GSERVERLIST_RESOLVER_H
#define GSERVERLIST_RESOLVER_H

/* Breakthrough can refresh two lists with up to four masters each. */
#define SERVERLIST_MAX_RESOLVERS 8

/* A lookup owns its hostname and never refers to a GServerList.  Cancel only
 * drops the caller's reference: the resolver may still be inside the OS. */
typedef struct GServerListResolver *GServerListResolverHandle;

int ServerListResolverStart(const char *hostname, GServerListResolverHandle *handle);
/* 0: pending, 1: resolved, -1: failed.  A completed poll consumes the handle. */
int ServerListResolverPoll(GServerListResolverHandle *handle, unsigned int *address);
void ServerListResolverCancel(GServerListResolverHandle *handle);

#endif
