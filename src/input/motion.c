#include <stdbool.h>
#include <time.h>
#include "../config.h"
#include "psp2/motion.h"
#include "Limelight.h"
#include "motion.h"
#include "../debug.h"
#include "vita.h"

#include "psp2/power.h"
#include "../thread_policy.h"

#include <pthread.h>
#include <psp2/kernel/threadmgr.h>



/* The Vita gives rad/s and G; the protocol wants deg/s and m/s2, gravity
 * included (LI_MOTION_TYPE_* in Limelight.h). Up to 2.0.0-rc.4 both were
 * multiplied by 28: turning counted for half, and leaning for three times too
 * much. Each game has its own sensitivity on top. */
#define DEG_PER_RAD 57.29578f
#define MS2_PER_G 9.80665f

bool active_motion_threads = false;

motion_data_state motion_state = {
    .motion_type_gyro_enabled = 0,
    .motion_type_accel_enabled = 0,
    .report_rate_gyro = 1,
    .report_rate_accel = 1,
};

/* The motion threads send through moonlight-common-c, whose locks are pthread
 * ones: they are pthreads (dubleyu/vita-moonlight-relay saw crashes in
 * sem_timedwait when kernel threads called in). */
static bool start_motion_thread(void *(*entry)(void *)) {
    pthread_t thread;
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, 0x40000);
    int err = pthread_create(&thread, &attr, entry, NULL);
    pthread_attr_destroy(&attr);
    if (err != 0)
        return false;
    pthread_detach(thread);
    return true;
}

bool vita_motion_init() {

    sceMotionStartSampling();
    sceMotionReset();

    return start_motion_thread(vitainput_motion_gyro_thread) &&
           start_motion_thread(vitainput_motion_accel_thread);
}

/* Delay between two reports for a rate asked by the host. Bounded so that an
 * unexpected rate (0, or above 500 Hz) can neither divide by zero nor turn the
 * thread into a busy loop. */
static SceUInt motion_period_us(uint32_t rate_hz) {
  if (rate_hz == 0)
    return 1000000;
  SceUInt period = 1000000 / rate_hz;
  return period < 2000 ? 2000 : period;
}

void *vitainput_motion_gyro_thread(void *argp) {
  bool placed = false;
  while (1) {
    if (motion_state.motion_type_gyro_enabled == true && active_motion_threads == true) {
      if (!placed) {
        // The configuration is loaded after this thread starts: place it once
        // a stream is running.
        thread_place(0, CORE_UI);
        placed = true;
      }
      motion_process_gyro();

      //TODO: Reporting battery events more than one time per second seems unwise
      //Possible solutions: New thread (heavy handed), using main thread (Idk)

      /* uint32_t battery_percent = scePowerGetBatteryLifePercent();
      
      uint8_t battery_state;
      if (scePowerIsBatteryCharging()) {
        battery_state = LI_BATTERY_STATE_CHARGING;
      } else {
        battery_state = LI_BATTERY_STATE_DISCHARGING;
      }

      LiSendControllerBatteryEvent(0, battery_state, battery_percent); */

    } else {
      placed = false;
      sceKernelDelayThread(1000000);
    }
    sceKernelDelayThread(motion_period_us(motion_state.report_rate_gyro));
  }
  
  return NULL;
}

void *vitainput_motion_accel_thread(void *argp) {
  bool placed = false;
  while (1) {
    if (motion_state.motion_type_accel_enabled == true && active_motion_threads == true) {
      if (!placed) {
        thread_place(0, CORE_UI);
        placed = true;
      }
      motion_process_accel();
    } else {
      placed = false;
      sceKernelDelayThread(1000000);
    }

    sceKernelDelayThread(motion_period_us(motion_state.report_rate_accel));
  }

  return NULL;
}

void motion_process_gyro() {
  SceMotionState motionState;
  sceMotionGetState(&motionState);

  float vx = motionState.angularVelocity.x;
  float vy = motionState.angularVelocity.z;
  float vz = motionState.angularVelocity.y * -1;

  vx = vx * DEG_PER_RAD;
  vy = vy * DEG_PER_RAD;
  vz = vz * DEG_PER_RAD;

  //vita_debug_log("Gyro: vx: %f vy: %f vz: %f", vx, vy, vz);
  LiSendControllerMotionEvent(0, LI_MOTION_TYPE_GYRO, vx, vy, vz);
}

void motion_process_accel() {
  SceMotionState motionState;
  sceMotionGetState(&motionState);

  /* The Vita gives the pull of gravity (lying flat: 0, 0, -1), a controller the
   * push that holds it (lying flat: 0, +1, 0): the other way round. */
  float vx = motionState.acceleration.x * -1;
  float vy = motionState.acceleration.z * -1;
  float vz = motionState.acceleration.y;

  vx = vx * MS2_PER_G;
  vy = vy * MS2_PER_G;
  vz = vz * MS2_PER_G;

  LiSendControllerMotionEvent(0, LI_MOTION_TYPE_ACCEL, vx, vy, vz);
}