#include "common/gsPlatform.h"
#include "common/gsPlatformSocket.h"
#include "gserverlist_resolver.h"

#if defined(_UNIX) && !defined(__EMSCRIPTEN__)
#include <pthread.h>
#elif defined(_WIN32) && !defined(_XBOX)
#include <windows.h>
#endif

/* DNS calls cannot reliably be interrupted on every platform.  A cancelled
 * lookup finishes in its detached worker, and the global cap keeps repeated
 * refreshes from creating an unbounded number of blocked threads. */


#if (defined(_UNIX) && !defined(__EMSCRIPTEN__)) || (defined(_WIN32) && !defined(_XBOX))
struct GServerListResolver {
    char *hostname;
    unsigned int address;
    int finished;
    int abandoned;
#if defined(_UNIX) && !defined(__EMSCRIPTEN__)
    pthread_mutex_t lock;
#else
    CRITICAL_SECTION lock;
#endif
};

#if defined(_UNIX) && !defined(__EMSCRIPTEN__)
static pthread_mutex_t resolverSlotsLock = PTHREAD_MUTEX_INITIALIZER;
static void LockSlots(void) { pthread_mutex_lock(&resolverSlotsLock); }
static void UnlockSlots(void) { pthread_mutex_unlock(&resolverSlotsLock); }
static void LockResolver(struct GServerListResolver *resolver) { pthread_mutex_lock(&resolver->lock); }
static void UnlockResolver(struct GServerListResolver *resolver) { pthread_mutex_unlock(&resolver->lock); }
static int InitResolverLock(struct GServerListResolver *resolver) { return pthread_mutex_init(&resolver->lock, NULL) == 0; }
static void DestroyResolverLock(struct GServerListResolver *resolver) { pthread_mutex_destroy(&resolver->lock); }
#else
static volatile LONG resolverSlotsLock = 0;
static void LockSlots(void) { while (InterlockedCompareExchange(&resolverSlotsLock, 1, 0) != 0) Sleep(0); }
static void UnlockSlots(void) { InterlockedExchange(&resolverSlotsLock, 0); }
static void LockResolver(struct GServerListResolver *resolver) { EnterCriticalSection(&resolver->lock); }
static void UnlockResolver(struct GServerListResolver *resolver) { LeaveCriticalSection(&resolver->lock); }
static int InitResolverLock(struct GServerListResolver *resolver) { InitializeCriticalSection(&resolver->lock); return 1; }
static void DestroyResolverLock(struct GServerListResolver *resolver) { DeleteCriticalSection(&resolver->lock); }
#endif

static unsigned int resolverSlots;

static void FreeResolver(struct GServerListResolver *resolver)
{
    DestroyResolverLock(resolver);
    free(resolver->hostname);
    free(resolver);
}

static unsigned int ResolveAddress(const char *hostname)
{
#ifdef SERVERLIST_RESOLVER_TEST
    extern unsigned int ServerListTestResolveAddress(const char *hostname);
    return ServerListTestResolveAddress(hostname);
#elif defined(_UNIX) && !defined(__EMSCRIPTEN__)
    struct addrinfo hints;
    struct addrinfo *result = NULL;
    unsigned int address = INADDR_NONE;

    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(hostname, NULL, &hints, &result) == 0) {
        if (result && result->ai_addr)
            address = ((struct sockaddr_in *)result->ai_addr)->sin_addr.s_addr;
        freeaddrinfo(result);
    }
    return address;
#else
    struct hostent *host = gethostbyname(hostname);
    return host && host->h_addr_list[0] ? *(unsigned int *)host->h_addr_list[0] : INADDR_NONE;
#endif
}

static void ResolveWorker(struct GServerListResolver *resolver)
{
    unsigned int address;
    int abandoned;

#if defined(_WIN32)
    SocketStartUp();
#endif
    address = ResolveAddress(resolver->hostname);
#if defined(_WIN32)
    SocketShutDown();
#endif

    LockResolver(resolver);
    resolver->address = address;
    resolver->finished = 1;
    abandoned = resolver->abandoned;
    UnlockResolver(resolver);

    LockSlots();
    --resolverSlots;
    UnlockSlots();

    if (abandoned)
        FreeResolver(resolver);
}

#if defined(_UNIX) && !defined(__EMSCRIPTEN__)
static void *ResolverThread(void *arg)
{
    ResolveWorker((struct GServerListResolver *)arg);
    return NULL;
}
#else
static DWORD WINAPI ResolverThread(void *arg)
{
    ResolveWorker((struct GServerListResolver *)arg);
    return 0;
}
#endif

int ServerListResolverStart(const char *hostname, GServerListResolverHandle *handle)
{
    struct GServerListResolver *resolver;
    size_t length;
#if defined(_UNIX) && !defined(__EMSCRIPTEN__)
    pthread_t thread;
#else
    HANDLE thread;
#endif

    *handle = NULL;
    if (!hostname || !*hostname)
        return -1;

    LockSlots();
    if (resolverSlots == SERVERLIST_MAX_RESOLVERS) {
        UnlockSlots();
        return -1;
    }
    ++resolverSlots;
    UnlockSlots();

    resolver = (struct GServerListResolver *)malloc(sizeof(*resolver));
    if (!resolver)
        goto failed;
    memset(resolver, 0, sizeof(*resolver));
    length = strlen(hostname) + 1;
    resolver->hostname = (char *)malloc(length);
    if (!resolver->hostname) {
        free(resolver);
        goto failed;
    }
    memcpy(resolver->hostname, hostname, length);
    if (!InitResolverLock(resolver)) {
        free(resolver->hostname);
        free(resolver);
        goto failed;
    }

#if defined(_UNIX) && !defined(__EMSCRIPTEN__)
    if (pthread_create(&thread, NULL, ResolverThread, resolver) != 0) {
        FreeResolver(resolver);
        goto failed;
    }
    pthread_detach(thread);
#else
    thread = CreateThread(NULL, 0, ResolverThread, resolver, 0, NULL);
    if (!thread) {
        FreeResolver(resolver);
        goto failed;
    }
    CloseHandle(thread);
#endif

    *handle = resolver;
    return 0;

failed:
    LockSlots();
    --resolverSlots;
    UnlockSlots();
    return -1;
}

int ServerListResolverPoll(GServerListResolverHandle *handle, unsigned int *address)
{
    struct GServerListResolver *resolver = *handle;
    unsigned int resolved;
    if (!resolver)
        return -1;
    LockResolver(resolver);
    if (!resolver->finished) {
        UnlockResolver(resolver);
        return 0;
    }
    resolved = resolver->address;
    UnlockResolver(resolver);
    *handle = NULL;
    FreeResolver(resolver);
    if (resolved == INADDR_NONE || resolved == INADDR_ANY)
        return -1;
    *address = resolved;
    return 1;
}

void ServerListResolverCancel(GServerListResolverHandle *handle)
{
    struct GServerListResolver *resolver = *handle;
    int finished;
    if (!resolver)
        return;
    *handle = NULL;
    LockResolver(resolver);
    finished = resolver->finished;
    resolver->abandoned = 1;
    UnlockResolver(resolver);
    if (finished)
        FreeResolver(resolver);
}

#else
/* On platforms without a threaded resolver the asynchronous API fails fast.
 * Numeric master addresses and the legacy synchronous API remain usable. */
int ServerListResolverStart(const char *hostname, GServerListResolverHandle *handle)
{
    (void)hostname;
    *handle = NULL;
    return -1;
}
int ServerListResolverPoll(GServerListResolverHandle *handle, unsigned int *address)
{
    (void)handle;
    (void)address;
    return -1;
}
void ServerListResolverCancel(GServerListResolverHandle *handle)
{
    *handle = NULL;
}
#endif
