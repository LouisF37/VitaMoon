/*
 * The locks and waits of the stream's threads (third_party/patches, 0009): the
 * queues and events of moonlight-common-c as they are, over a model of the
 * Vita's kernel that refuses what the real one refuses (a lock taken twice,
 * given back by another thread, a wait without its lock). A wake-up that got
 * lost would stop everything for ever: seen by the guard.
 */
#include "test.h"
#include "Platform.h"
#include "PlatformThreads.h"
#include "LinkedBlockingQueue.h"

#include <psp2/kernel/processmgr.h>
#include <pthread.h>
#include <sched.h>
#include <stdlib.h>
#include <unistd.h>

/* ---------------- the kernel ---------------- */

#define IDS 512
static struct { int used; pthread_mutex_t m; unsigned long owner; } mutexes[IDS];
static struct { int used; pthread_cond_t c; int mutex; } conds[IDS];
static pthread_mutex_t making = PTHREAD_MUTEX_INITIALIZER;
static volatile long refused, waits;
#define SELF ((unsigned long)pthread_self())

static int refuse(const char *why) {
  if (__sync_fetch_and_add(&refused, 1) < 5)
    printf("    kernel: %s\n", why);
  return -1;
}
static unsigned long owner_of(int i) { return __atomic_load_n(&mutexes[i].owner, __ATOMIC_ACQUIRE); }
static void set_owner(int i, unsigned long to) { __atomic_store_n(&mutexes[i].owner, to, __ATOMIC_RELEASE); }
static bool known(int i, const void *table) { return i > 0 && i < IDS && (table == mutexes ? mutexes[i].used : conds[i].used); }

SceUID sceKernelCreateMutex(const char *name, SceUInt attr, int count, SceKernelMutexOptParam *option) {
  pthread_mutex_lock(&making);
  int i = 1;
  while (i < IDS - 1 && mutexes[i].used) i++;
  mutexes[i].used = 1;
  set_owner(i, 0);
  pthread_mutex_init(&mutexes[i].m, NULL);
  pthread_mutex_unlock(&making);
  return i;
}
int sceKernelDeleteMutex(SceUID i) {
  if (!known(i, mutexes) || owner_of(i)) return refuse("a mutex deleted while it is held, or twice");
  mutexes[i].used = 0;
  return 0;
}
int sceKernelLockMutex(SceUID i, int count, unsigned int *timeout) {
  if (!known(i, mutexes)) return refuse("an unknown mutex locked");
  if (owner_of(i) == SELF) return refuse("a mutex locked twice by the same thread");
  pthread_mutex_lock(&mutexes[i].m);
  set_owner(i, SELF);
  return 0;
}
int sceKernelUnlockMutex(SceUID i, int count) {
  if (!known(i, mutexes) || owner_of(i) != SELF) return refuse("a mutex given back by another thread");
  set_owner(i, 0);
  pthread_mutex_unlock(&mutexes[i].m);
  return 0;
}
SceUID sceKernelCreateCond(const char *name, SceUInt attr, SceUID mutex, const SceKernelCondOptParam *option) {
  if (!known(mutex, mutexes)) return refuse("a condition without a mutex");
  pthread_mutex_lock(&making);
  int i = 1;
  while (i < IDS - 1 && conds[i].used) i++;
  conds[i].used = 1;
  conds[i].mutex = mutex;
  pthread_cond_init(&conds[i].c, NULL);
  pthread_mutex_unlock(&making);
  return i;
}
int sceKernelDeleteCond(SceUID i) {
  if (!known(i, conds)) return refuse("a condition deleted twice");
  conds[i].used = 0;
  return 0;
}
int sceKernelSignalCond(SceUID i) {
  if (!known(i, conds)) return -1;   /* gone meanwhile: refused there too, without harm */
  pthread_cond_signal(&conds[i].c);
  return 0;
}
int sceKernelWaitCond(SceUID i, unsigned int *timeout) {
  if (!known(i, conds) || owner_of(conds[i].mutex) != SELF) return refuse("a wait without its lock");
  int m = conds[i].mutex;
  __sync_fetch_and_add(&waits, 1);
  set_owner(m, 0);
  pthread_cond_wait(&conds[i].c, &mutexes[m].m);
  set_owner(m, SELF);
  return 0;
}

static bool kernel = true;
bool LiVitaKernelWaits(void) { return kernel; }
SceUInt64 sceKernelGetProcessTimeWide(void) { return 0; }
int enet_initialize(void) { return 0; }
void enet_deinitialize(void) {}
int initializePlatformSockets(void) { return 0; }
void cleanupPlatformSockets(void) {}
void enterLowLatencyMode(void) {}
void exitLowLatencyMode(void) {}

/* ---------------- the threads ---------------- */

typedef struct { LINKED_BLOCKING_QUEUE_ENTRY entry; long value; } item;
static LINKED_BLOCKING_QUEUE queue;
static PLT_EVENT done, ping, pong;
static long got, sum;
static volatile long progress;
static long each;

static void consume(void *context) {
  item *i;
  int ret;
  while ((ret = LbqWaitForQueueElement(&queue, (void **)&i)) != LBQ_INTERRUPTED) {
    __sync_fetch_and_add(&progress, 1);
    if (ret == LBQ_USER_WAKE)
      continue;
    got++;
    sum += i->value;
    free(i);
  }
  PltSetEvent(&done);
}

static void produce(void *context) {
  unsigned r = (unsigned)(long)context * 7919 + 1;
  for (long k = 1; k <= each; k++) {
    item *i = malloc(sizeof(*i));
    i->value = k;
    while (LbqOfferQueueItem(&queue, i, &i->entry) == LBQ_BOUND_EXCEEDED)
      sched_yield();
    r = r * 1103515245 + 12345;
    if ((r >> 16) % 50 == 0) usleep((r >> 8) % 30);
    if ((r >> 16) % 97 == 0) LbqSignalQueueUserWake(&queue);
  }
}

static void answer(void *context) {
  for (long k = 0; k < each * 4; k++) {
    PltWaitForEvent(&ping);
    PltClearEvent(&ping);
    PltSetEvent(&pong);
  }
}

static void *guard(void *arg) {
  long last = -1;
  for (int still = 0; still < 20;) {
    sleep(1);
    still = progress == last ? still + 1 : 0;
    last = progress;
  }
  printf("  FAIL  stopped: a wake-up was lost\n");
  fflush(stdout);
  _exit(1);
}

static void run(const char *what) {
  bool all = true;
  each = 1000;
  for (int turn = 0; turn < 60; turn++) {
    int producers = 1 + turn % 3;
    PLT_THREAD c, p[3];
    got = sum = 0;
    LbqInitializeLinkedBlockingQueue(&queue, turn % 2 ? 15 : 64);
    PltCreateEvent(&done);
    PltCreateThread("consumer", consume, NULL, &c);
    for (long i = 0; i < producers; i++) PltCreateThread("producer", produce, (void *)(i + 1), &p[i]);
    for (int i = 0; i < producers; i++) PltJoinThread(&p[i]);
    bool cut = turn % 4 == 3;       /* the end of a stream: what waits is left */
    if (cut) LbqSignalQueueShutdown(&queue); else LbqSignalQueueDrain(&queue);
    PltWaitForEvent(&done);
    PltJoinThread(&c);
    if (!cut) all = all && got == producers * each && sum == producers * each * (each + 1) / 2;
    PLINKED_BLOCKING_QUEUE_ENTRY e = LbqDestroyLinkedBlockingQueue(&queue);
    while (e) {
      PLINKED_BLOCKING_QUEUE_ENTRY next = e->flink;
      free(e->data);
      e = next;
    }
    PltCloseEvent(&done);
  }
  PltCreateEvent(&ping);
  PltCreateEvent(&pong);
  PLT_THREAD t;
  PltCreateThread("answer", answer, NULL, &t);
  for (long k = 0; k < each * 4; k++) {
    PltSetEvent(&ping);
    PltWaitForEvent(&pong);
    PltClearEvent(&pong);
    __sync_fetch_and_add(&progress, 1);
  }
  PltJoinThread(&t);
  PltCloseEvent(&ping);
  PltCloseEvent(&pong);
  CHECK(all, what);
}

int main(void) {
  TEST_BEGIN("waits of the stream's threads");
  pthread_t g;
  pthread_create(&g, NULL, guard, NULL);
  run("the kernel's waits: 60 queues opened and closed, every message received once");
  CHECK(refused == 0 && waits > 0, "nothing that the kernel refuses");
  long before = waits;
  kernel = false;
  run("pthread's waits, with the setting off: the same");
  CHECK(waits == before, "the setting off: the kernel's are not used at all");
  return TEST_END();
}
