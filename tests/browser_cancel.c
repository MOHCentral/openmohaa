/* Synthetic GameSpy browser regression.  DNS is stubbed and the only TCP
 * endpoint is an in-process listener bound to loopback. */
#define current_time browser_test_time
#include "../code/gamespy/gserverlist.c"
#undef current_time

#include <pthread.h>
#include <sys/time.h>
#include <unistd.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); \
    exit(1); \
} } while (0)

static gsi_time fakeTime = 100;
static const char *masterHost = "slow.test";
static int masterPort = 1;
static unsigned int masterCount = 1;
static pthread_t uiThread;
static unsigned int callbacks;
static unsigned int resolvedCalls;
static int releaseResolvers;
static pthread_mutex_t lookupLock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t lookupChanged = PTHREAD_COND_INITIALIZER;

gsi_time browser_test_time(void) { return fakeTime; }
unsigned int ServerListGetNumMasters(void) { return masterCount; }
const char *ServerListGetHost(int index) { CHECK(index == 0); return masterHost; }
int ServerListGetMsPort(int index) { CHECK(index == 0); return masterPort; }

unsigned int ServerListTestResolveAddress(const char *hostname)
{
    CHECK(strcmp(hostname, "slow.test") == 0 || strcmp(hostname, "fail.test") == 0);
    pthread_mutex_lock(&lookupLock);
    ++resolvedCalls;
    pthread_cond_broadcast(&lookupChanged);
    while (!releaseResolvers && strcmp(hostname, "slow.test") == 0)
        pthread_cond_wait(&lookupChanged, &lookupLock);
    pthread_mutex_unlock(&lookupLock);
    return strcmp(hostname, "fail.test") == 0 ? INADDR_NONE : inet_addr("127.0.0.1");
}

static void BrowserCallback(GServerList list, int message, void *instance, void *one, void *two)
{
    (void)list; (void)message; (void)instance; (void)one; (void)two;
    CHECK(pthread_equal(pthread_self(), uiThread));
    ++callbacks;
}

static double Milliseconds(void)
{
    struct timeval time;
    gettimeofday(&time, NULL);
    return time.tv_sec * 1000.0 + time.tv_usec / 1000.0;
}

static void Quick(double started)
{
    CHECK(Milliseconds() - started < 500.0);
}

static GServerList NewList(void)
{
    GServerList list = ServerListNew("test", "test", "abcdef", 4, (void *)BrowserCallback, 1, NULL);
    CHECK(list != NULL);
    return list;
}

static void WaitForLookups(unsigned int count)
{
    double until = Milliseconds() + 2000.0;
    while (Milliseconds() < until) {
        pthread_mutex_lock(&lookupLock);
        unsigned int seen = resolvedCalls;
        pthread_mutex_unlock(&lookupLock);
        if (seen >= count)
            return;
        usleep(1000);
    }
    CHECK(0 && "resolver did not start");
}

static unsigned int LookupCount(void)
{
    unsigned int count;
    pthread_mutex_lock(&lookupLock);
    count = resolvedCalls;
    pthread_mutex_unlock(&lookupLock);
    return count;
}

static void TestBlockedDnsAndCancellation(void)
{
    GServerList lists[SERVERLIST_MAX_RESOLVERS + 1];
    double started;
    int i;

    for (i = 0; i < SERVERLIST_MAX_RESOLVERS; ++i) {
        lists[i] = NewList();
        started = Milliseconds();
        CHECK(ServerListUpdate(lists[i], 1) == 0);
        CHECK(ServerListState(lists[i]) == sl_listxfer);
        Quick(started);
    }
    WaitForLookups(SERVERLIST_MAX_RESOLVERS);
    for (i = 0; i < SERVERLIST_MAX_RESOLVERS; ++i) {
        started = Milliseconds();
        CHECK(ServerListThink(lists[i]) == 0);
        CHECK(ServerListState(lists[i]) == sl_listxfer);
        Quick(started);
    }

    lists[SERVERLIST_MAX_RESOLVERS] = NewList();
    started = Milliseconds();
    CHECK(ServerListUpdate(lists[SERVERLIST_MAX_RESOLVERS], 1) == 0);
    CHECK(ServerListThink(lists[SERVERLIST_MAX_RESOLVERS]) == 0);
    CHECK(ServerListState(lists[SERVERLIST_MAX_RESOLVERS]) == sl_idle);
    Quick(started);
    CHECK(LookupCount() == SERVERLIST_MAX_RESOLVERS); /* bounded even after an extra refresh */

    fakeTime += 10001;
    started = Milliseconds();
    ServerListThink(lists[0]); /* a DNS call can outlive its list timeout */
    CHECK(ServerListState(lists[0]) == sl_idle);
    Quick(started);

    for (i = 0; i < SERVERLIST_MAX_RESOLVERS + 1; ++i) {
        started = Milliseconds();
        CHECK(ServerListHalt(lists[i]) == 0);
        CHECK(ServerListState(lists[i]) == sl_idle);
        CHECK(ServerListThink(lists[i]) == 0); /* no restart after halt */
        ServerListFree(lists[i]);
        Quick(started);
    }

    pthread_mutex_lock(&lookupLock);
    releaseResolvers = 1;
    pthread_cond_broadcast(&lookupChanged);
    pthread_mutex_unlock(&lookupLock);

    /* Once the detached OS calls return, another update gets a fresh lookup. */
    lists[0] = NewList();
    started = Milliseconds();
    do {
        CHECK(ServerListUpdate(lists[0], 1) == 0);
        ServerListThink(lists[0]);
        if (LookupCount() > SERVERLIST_MAX_RESOLVERS)
            break;
        ServerListHalt(lists[0]);
        usleep(1000);
    } while (Milliseconds() - started < 2000.0);
    CHECK(LookupCount() > SERVERLIST_MAX_RESOLVERS);
    ServerListFree(lists[0]);
}

static void TestStalledLoopbackMaster(void)
{
    struct sockaddr_in address;
    socklen_t addressLength = sizeof(address);
    int listener = socket(AF_INET, SOCK_STREAM, 0);
    int connection = -1;
    GServerList list;
    double started;
    CHECK(listener >= 0);
    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    address.sin_port = 0;
    CHECK(bind(listener, (struct sockaddr *)&address, sizeof(address)) == 0);
    CHECK(listen(listener, 1) == 0);
    CHECK(getsockname(listener, (struct sockaddr *)&address, &addressLength) == 0);
    masterHost = "127.0.0.1";
    masterPort = ntohs(address.sin_port);
    list = NewList();
    started = Milliseconds();
    CHECK(ServerListUpdate(list, 1) == 0);
    CHECK(ServerListState(list) == sl_listxfer);
    ServerListThink(list); /* connected, but the master sends no challenge */
    Quick(started);
    CHECK(ServerListState(list) == sl_listxfer);
    CHECK(SetSockBlocking(listener, 0));
    started = Milliseconds();
    while (connection < 0 && Milliseconds() - started < 2000.0) {
        connection = accept(listener, NULL, NULL);
        if (connection < 0)
            usleep(1000);
    }
    CHECK(connection >= 0);
    CHECK(send(connection, "\\secure\\", 8, 0) == 8);
    started = Milliseconds();
    ServerListThink(list);
    CHECK(list->slsockets[0].socketstate == ls_connecting);
    Quick(started);
    CHECK(send(connection, "123456", 6, 0) == 6);
    started = Milliseconds();
    while (list->slsockets[0].socketstate == ls_connecting && Milliseconds() - started < 2000.0) {
        double tick = Milliseconds();
        ServerListThink(list);
        Quick(tick);
        usleep(1000);
    }
    CHECK(list->slsockets[0].socketstate == ls_connected);
    fakeTime += 10001;
    started = Milliseconds();
    ServerListThink(list);
    CHECK(ServerListState(list) == sl_idle);
    Quick(started);
    ServerListFree(list);
    close(connection);
    close(listener);

    /* A retry begins at the first master again and is independently cancellable. */
    masterPort = 1;
    list = NewList();
    CHECK(ServerListUpdate(list, 1) == 0);
    CHECK(list->startslindex == 1);
    ServerListHalt(list);
    CHECK(ServerListState(list) == sl_idle);
    CHECK(ServerListUpdate(list, 1) == 0);
    CHECK(list->startslindex == 1);
    ServerListFree(list);
}

static void TestStalledMasterKeepsCompleteRecords(void)
{
    GServerList list = NewList();
    list->async = 1;
    list->querytype = qt_status;
    list->nextupdate = 0;
    list->startslindex = masterCount;
    CHECK(InitUpdateList(list) == 0);
    ServerListModeChange(list, sl_listxfer);
    ServerListAddServer(list, inet_addr("127.0.0.1"), 1, qt_status);
    // The last master timed out after sending this record, before its final marker.
    CHECK(ServerListThink(list) == 0);
    CHECK(ServerListState(list) == sl_querying);
    CHECK(list->updatesinitialized);
    CHECK(ServerListHalt(list) == 0);
    CHECK(ServerListState(list) == sl_idle);
    CHECK(!list->updatesinitialized);
    ServerListFree(list);
}

static void TestFailedResolution(void)
{
    GServerList list;
    unsigned int previous = LookupCount();
    double until = Milliseconds() + 2000.0;
    masterHost = "fail.test";
    list = NewList();
    CHECK(ServerListUpdate(list, 1) == 0);
    WaitForLookups(previous + 1);
    while (ServerListState(list) != sl_idle && Milliseconds() < until) {
        double tick = Milliseconds();
        ServerListThink(list);
        Quick(tick);
        usleep(1000);
    }
    CHECK(ServerListState(list) == sl_idle);
    ServerListFree(list);
}

static void TestAuxUpdateDoesNotFetchMasters(void)
{
    GServerList list;
    unsigned int previous = LookupCount();
    masterHost = "slow.test";
    list = NewList();
    CHECK(ServerListAuxUpdate(list, "127.0.0.1", 1, 1, qt_status) == 0);
    CHECK(ServerListState(list) == sl_querying);
    ServerListThink(list);
    fakeTime += SERVER_TIMEOUT + 1;
    ServerListThink(list);
    ServerListThink(list);
    CHECK(ServerListState(list) == sl_idle);
    CHECK(LookupCount() == previous);
    ServerListFree(list);
}

static void TestOverlappingMasterReplies(void)
{
    /* The first master has finished an empty list. A second master already
     * connected and can still supply servers using the same query sockets. */
    GServerList list = NewList();
    list->async = 1;
    list->abortupdate = 0;
    list->nextupdate = 0;
    list->startslindex = masterCount;
    list->slsockets[0].socketstate = ls_connected;
    CHECK(InitUpdateList(list) == 0);
    ServerListModeChange(list, sl_querying);
    CHECK(ServerListQueryLoop(list) == 0);
    CHECK(ServerListState(list) == sl_listxfer);
    CHECK(list->updatesinitialized);
    CHECK(list->updatelist[0].s != INVALID_SOCKET);
    ServerListCloseSocket(&list->slsockets[0]);
    ServerListModeChange(list, sl_querying);
    CHECK(ServerListQueryLoop(list) == 0);
    CHECK(ServerListState(list) == sl_idle);
    CHECK(!list->updatesinitialized);
    ServerListFree(list);
}

int main(void)
{
    uiThread = pthread_self();
    TestBlockedDnsAndCancellation();
    TestStalledLoopbackMaster();
    TestFailedResolution();
    TestStalledMasterKeepsCompleteRecords();
    TestOverlappingMasterReplies();
    TestAuxUpdateDoesNotFetchMasters();
    masterCount = 0;
    GServerList list = NewList();
    CHECK(ServerListUpdate(list, 0) == 0); /* legacy synchronous entry point */
    CHECK(ServerListState(list) == sl_idle);
    ServerListFree(list);
    CHECK(callbacks > 0);
    puts("browser cancellation and retry: ok");
    return 0;
}
