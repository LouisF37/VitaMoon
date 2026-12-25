/*
 * What moonlight-common-c does with the frames that follow a lost one
 * (VideoDepacketizer.c, third_party/patches/moonlight-common-c 0006): the
 * picture stops until a key frame, or goes on damaged with "Keep going after a
 * loss"; a key frame that does not come is asked for again.
 *
 * The real file is compiled here, with a stand-in for the parts around it.
 */
#include "test.h"
#include <stdlib.h>
#include <string.h>

#include "VideoDepacketizer.c"

/* ---- the parts around it ---- */

STREAM_CONFIGURATION StreamConfig;
DECODER_RENDERER_CALLBACKS VideoCallbacks;
CONNECTION_LISTENER_CALLBACKS ListenerCallbacks;
int NegotiatedVideoFormat = VIDEO_FORMAT_H264;
int AppVersionQuad[4] = {7, 1, 431, -1};   /* Sunshine */

static int asked, delivered, delivered_idr, last_delivered;
static bool keep_going;

bool LiVitaContinueOnLoss(void) { return keep_going; }
void LiRequestIdrFrame(void) { asked++; }
void connectionDetectedFrameLoss(uint32_t start, uint32_t end) { asked++; }
void connectionReceivedCompleteFrame(uint32_t frame, bool ltr) {}
bool isReferenceFrameInvalidationEnabled(void) { return false; }
void notifyKeyFrameReceived(void) {}
bool LiGetCurrentHostDisplayHdrMode(void) { return false; }
uint64_t PltGetMicroseconds(void) { return 1; }
int PltCreateMutex(PLT_MUTEX *m) { return 0; }
void PltDeleteMutex(PLT_MUTEX *m) {}
static int locked;
void PltLockMutex(PLT_MUTEX *m) { if (locked) abort(); locked = 1; }
void PltUnlockMutex(PLT_MUTEX *m) { if (!locked) abort(); locked = 0; }

/* The queue to the decoder: one frame at a time, decoded at once. */
static int decoder_answer = DR_OK;
int LbqInitializeLinkedBlockingQueue(PLINKED_BLOCKING_QUEUE q, int bound) { return 0; }
PLINKED_BLOCKING_QUEUE_ENTRY LbqDestroyLinkedBlockingQueue(PLINKED_BLOCKING_QUEUE q) { return NULL; }
PLINKED_BLOCKING_QUEUE_ENTRY LbqFlushQueueItems(PLINKED_BLOCKING_QUEUE q) { return NULL; }
void LbqSignalQueueShutdown(PLINKED_BLOCKING_QUEUE q) {}
void LbqSignalQueueUserWake(PLINKED_BLOCKING_QUEUE q) {}
int LbqWaitForQueueElement(PLINKED_BLOCKING_QUEUE q, void **data) { return LBQ_INTERRUPTED; }
int LbqPollQueueElement(PLINKED_BLOCKING_QUEUE q, void **data) { return LBQ_NO_ELEMENT; }
int LbqPeekQueueElement(PLINKED_BLOCKING_QUEUE q, void **data) { return LBQ_NO_ELEMENT; }
int LbqGetItemCount(PLINKED_BLOCKING_QUEUE q) { return 0; }
static VIDEO_FRAME_HANDLE waiting_frame;
int LbqOfferQueueItem(PLINKED_BLOCKING_QUEUE q, void *data, PLINKED_BLOCKING_QUEUE_ENTRY entry) {
  PQUEUED_DECODE_UNIT unit = data;
  delivered++;
  delivered_idr += unit->decodeUnit.frameType == FRAME_TYPE_IDR;
  last_delivered = unit->decodeUnit.frameNumber;
  waiting_frame = data;
  return LBQ_SUCCESS;
}

void BbInitializeWrappedBuffer(PBYTE_BUFFER b, char *data, int offset, int length, int order) {}
bool BbGet16(PBYTE_BUFFER b, uint16_t *v) { *v = 0; return true; }

/* ---- a PC that sends frames ---- */

static unsigned frame, packet;
static uint64_t now_us;

static void start(bool go_on) {
  static bool open;
  if (open)
    destroyVideoDepacketizer();
  open = true;
  keep_going = go_on;
  decoder_answer = DR_OK;
  frame = 1;
  packet = 0;
  now_us = 1000000;
  asked = delivered = delivered_idr = last_delivered = 0;
  initializeVideoDepacketizer(1024);
}

/* The next frame, whole, in two packets. */
static void send_frame(bool idr) {
  static const uint8_t k_idr[] = {1, 0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 1, 0x67, 1, 2, 0, 0, 0, 1, 0x68, 3, 0, 0, 0, 1, 0x65, 9, 9};
  static const uint8_t k_p[] = {1, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 1, 0x41, 9, 9, 9};
  for (int part = 0; part < 2; part++) {
    const uint8_t *payload = part ? k_p + 13 : idr ? k_idr : k_p;
    int size = part ? 3 : idr ? (int)sizeof(k_idr) : (int)sizeof(k_p);
    int length = sizeof(RTP_PACKET) + sizeof(NV_VIDEO_PACKET) + size;
    char *buffer = calloc(1, length + sizeof(RTPV_QUEUE_ENTRY) + 16);
    PRTPV_QUEUE_ENTRY entry = (PRTPV_QUEUE_ENTRY)(buffer + ((length + 15) & ~15));
    PNV_VIDEO_PACKET nv = (PNV_VIDEO_PACKET)(buffer + sizeof(RTP_PACKET));
    nv->streamPacketIndex = (packet++ & 0xFFFFFF) << 8;
    nv->frameIndex = frame;
    nv->flags = FLAG_CONTAINS_PIC_DATA | (part ? FLAG_EOF : FLAG_SOF);
    memcpy(nv + 1, payload, size);
    entry->packet = (PRTP_PACKET)buffer;
    entry->length = length;
    entry->receiveTimeUs = now_us;
    queueRtpPacket(entry);
  }
  frame++;
  now_us += 16667;
  if (waiting_frame) {
    VIDEO_FRAME_HANDLE f = waiting_frame;
    waiting_frame = NULL;
    LiCompleteVideoFrame(f, decoder_answer);
  }
}

/* The next frame lost on the way; told: the receiver saw it was incomplete. */
static void lose_frame(bool told) {
  packet += 2;
  if (told)
    notifyFrameLost(frame, false);
  frame++;
  now_us += 16667;
}

static void send_frames(int n) {
  while (n-- > 0)
    send_frame(false);
}

int main(void) {
  TEST_BEGIN("frames after a loss");

  start(false);
  send_frames(3);
  CHECK(delivered == 0, "nothing before the first key frame");
  send_frame(true);
  send_frames(10);
  CHECK(delivered == 11 && delivered_idr == 1 && asked == 0, "then every frame");

  /* the picture stops (default) */
  lose_frame(true);
  CHECK(asked == 0, "a loss: the key frame is not asked for while the network is down");
  send_frame(false);
  CHECK(asked == 1 && delivered == 11, "the first whole frame asks for it, and is not shown");
  send_frames(10);
  CHECK(asked == 1 && delivered == 11, "the next ones wait, without asking at each frame");
  send_frame(true);
  send_frame(false);
  CHECK(delivered == 13, "the key frame repairs the picture");

  /* the key frame itself is lost */
  lose_frame(true);
  send_frame(false);
  asked = 0;
  lose_frame(false);                  /* the answer, lost too */
  send_frame(false);
  CHECK(asked == 1, "another loss while waiting asks again at the next whole frame");
  asked = 0;
  send_frames(29);
  CHECK(asked == 0, "half a second is left to the PC");
  send_frames(3);
  CHECK(asked == 1, "then the key frame is asked for again");
  send_frames(25);
  CHECK(asked == 1, "once each half second");
  send_frames(10);
  CHECK(asked == 2, "until it comes");
  int before = delivered;
  send_frame(true);
  send_frames(60);
  CHECK(asked == 2 && delivered == before + 61, "then no more");

  /* the picture goes on */
  start(true);
  send_frames(2);
  lose_frame(true);
  send_frames(2);
  CHECK(delivered == 0, "keep going: still nothing before the first key frame");
  send_frame(true);
  send_frames(4);
  asked = 0;
  before = delivered;
  lose_frame(true);
  send_frame(false);
  CHECK(delivered == before + 1 && asked == 1, "the frame after the loss is shown, and asks for a key frame");
  send_frames(10);
  CHECK(delivered == before + 11 && asked == 1, "the next ones too, without asking again");
  send_frames(25);
  CHECK(asked == 2, "asked again after half a second");
  send_frame(true);
  send_frames(60);
  CHECK(asked == 2 && delivered == before + 97, "the key frame ends it");
  lose_frame(false);
  lose_frame(false);
  before = delivered;
  send_frame(false);
  CHECK(delivered == before + 1 && asked == 3, "a loss seen only at the next frame: the same");

  /* the decoder refuses the damaged picture */
  decoder_answer = DR_NEED_IDR;
  send_frame(false);
  decoder_answer = DR_OK;
  before = delivered;
  send_frames(5);
  CHECK(delivered == before, "refused by the decoder: the picture stops until the key frame");
  send_frame(true);
  send_frame(false);
  CHECK(delivered == before + 2, "which repairs it");

  /* turned off while playing */
  keep_going = false;
  lose_frame(true);
  before = delivered;
  send_frames(3);
  CHECK(delivered == before, "the setting changed during the stream applies to the next loss");

  destroyVideoDepacketizer();
  return TEST_END();
}
