/* SPDX-License-Identifier: Apache-2.0
 *
 * vr-fakehost: a headset-less stand-in for the steamac VR host on the guest link (include/steamac_vr_guest.h),
 * socket transport. It paces frames at a fixed refresh rate, serves poses and inputs from a synthetic motion
 * model plus an optional script (recorded or hand-written), and checks and logs every submit and haptic event.
 *
 *   vr-fakehost --socket PATH [--script FILE] [--log FILE] [--hz 90] [--profile touch|index] [--once] [--live-view]
 *               [--pacer N]
 *
 * --pacer N (N >= 2) answers like steamac-vm's exporter in front of a pacer that releases every Nth frame (spacewarp:
 * 2), each visible 1 ms after its wake-up as a real link delivers it: until then a frame request gets a local frame
 * flagged SVR_FRAME_PACER_LIVE, due at the pacer's next wake-up. A submit of any frame but the pacer's is an error
 * (the runtime rendered a frame the headset never asked for).
 *
 * Script lines (frame-keyed, so a replay is deterministic whatever the client's frame rate):
 *   <frame> in <L|R> <input-name> <value>          e.g.  20 in R TRIGGER_VALUE 1
 *   <frame> pose <dev> qx qy qz qw px py pz        dev: HEAD LEFT_GRIP LEFT_AIM RIGHT_GRIP RIGHT_AIM
 *   <frame> velocity <dev> vx vy vz wx wy wz
 *   <frame> disconnect | connect
 *   <frame> hand <L|R> open|fist|lost|controller   optical hand tracking (SVR_HANDS): the controller is put down and
 *                                                   the hand is seen open / as a fist / not seen; or picked up again
 *   <frame> body on|lost|off                      body tracking (SVR_BODY): eight trackers at fixed spots, eight
 *                                                   without a valid pose, or none
 * An input keeps its value until changed. A scripted pose replaces the synthetic one from that frame on.
 * Log lines (JSON): {"ev":"hello"...}, {"ev":"submit",...,"ok":true}, {"ev":"haptic",...}, {"ev":"summary",...}.
 */
#define _GNU_SOURCE
#include <errno.h>
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

#include "steamac_vr_guest.h"

static const char *dev_names[SVR_DEV_COUNT] = {"HEAD", "LEFT_GRIP", "LEFT_AIM", "RIGHT_GRIP", "RIGHT_AIM"};
static const char *in_names[SVR_IN_COUNT] = {
    "TRIGGER_VALUE", "TRIGGER_CLICK", "TRIGGER_TOUCH",  "SQUEEZE_VALUE",  "SQUEEZE_CLICK",  "SQUEEZE_FORCE",
    "THUMBSTICK_X",  "THUMBSTICK_Y",  "THUMBSTICK_CLICK", "THUMBSTICK_TOUCH", "A_CLICK",     "A_TOUCH",
    "B_CLICK",       "B_TOUCH",       "MENU_CLICK",     "SYSTEM_CLICK",   "THUMBREST_TOUCH", "TRACKPAD_X",
    "TRACKPAD_Y",    "TRACKPAD_TOUCH", "TRACKPAD_FORCE"};

enum { EV_IN, EV_POSE, EV_VEL, EV_CONN, EV_HAND, EV_BODY };
enum { HAND_CONTROLLER, HAND_OPEN, HAND_FIST, HAND_LOST };
static const char *hand_modes[] = {"controller", "open", "fist", "lost"};
struct event {
  uint64_t frame;
  int kind, hand, id, dev;
  float v[7];
};

static struct event *events;
static size_t n_events;
static FILE *logf_;
static double hz = 90;
static uint32_t profile = SVR_PROFILE_TOUCH;
static int64_t t0;

/* per-frame issued info, to check submits against */
#define HIST 256
static struct {
  uint64_t frame;
  int64_t display;
  struct svr_pose head;
} hist[HIST];

static struct {
  unsigned frames, submits, submit_errors, haptics, hellos, hand_queries, body_queries;
} stats;

static int64_t now_ns(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (int64_t)ts.tv_sec * 1000000000 + ts.tv_nsec;
}

static int find_name(const char *const *names, int n, const char *s) {
  for (int i = 0; i < n; i++)
    if (!strcmp(names[i], s)) return i;
  return -1;
}

static int load_script(const char *path) {
  FILE *f = fopen(path, "r");
  if (!f) return -1;
  char line[512];
  int ln = 0;
  while (fgets(line, sizeof(line), f)) {
    ln++;
    char *p = line;
    while (*p == ' ' || *p == '\t') p++;
    if (*p == '#' || *p == '\n' || !*p) continue;
    struct event e = {0};
    char kind[32] = "", a[64] = "", b[64] = "";
    unsigned long long fr;
    if (sscanf(p, "%llu %31s", &fr, kind) != 2) goto bad;
    e.frame = fr;
    if (!strcmp(kind, "in")) {
      float v;
      if (sscanf(p, "%*u %*s %63s %63s %f", a, b, &v) != 3) goto bad;
      e.kind = EV_IN;
      e.hand = a[0] == 'R' || a[0] == 'r';
      e.id = find_name(in_names, SVR_IN_COUNT, b);
      e.v[0] = v;
      if (e.id < 0) goto bad;
    } else if (!strcmp(kind, "pose") || !strcmp(kind, "velocity")) {
      int want = !strcmp(kind, "pose") ? 7 : 6;
      e.kind = want == 7 ? EV_POSE : EV_VEL;
      if (sscanf(p, "%*u %*s %63s %f %f %f %f %f %f %f", a, &e.v[0], &e.v[1], &e.v[2], &e.v[3], &e.v[4], &e.v[5],
                 &e.v[6]) < 1 + want)
        goto bad;
      e.dev = find_name(dev_names, SVR_DEV_COUNT, a);
      if (e.dev < 0) goto bad;
    } else if (!strcmp(kind, "disconnect") || !strcmp(kind, "connect")) {
      e.kind = EV_CONN;
      e.v[0] = !strcmp(kind, "connect");
    } else if (!strcmp(kind, "body")) {
      if (sscanf(p, "%*u %*s %63s", a) != 1) goto bad;
      e.kind = EV_BODY;
      if (!strcmp(a, "on")) e.v[0] = 1;
      else if (!strcmp(a, "lost")) e.v[0] = 2; /* listed, no valid pose: the headset lost the body */
      else if (!strcmp(a, "off")) e.v[0] = 0;
      else goto bad;
    } else if (!strcmp(kind, "hand")) {
      if (sscanf(p, "%*u %*s %63s %63s", a, b) != 2) goto bad;
      e.kind = EV_HAND;
      e.hand = a[0] == 'R' || a[0] == 'r';
      e.id = find_name(hand_modes, 4, b);
      if (e.id < 0) goto bad;
    } else {
      goto bad;
    }
    events = realloc(events, (n_events + 1) * sizeof(*events));
    events[n_events++] = e;
    continue;
  bad:
    fprintf(stderr, "vr-fakehost: %s:%d: cannot parse: %s", path, ln, line);
    fclose(f);
    return -1;
  }
  fclose(f);
  /* insertion sort by frame, stable: lines of one frame keep their order */
  for (size_t i = 1; i < n_events; i++)
    for (size_t j = i; j > 0 && events[j - 1].frame > events[j].frame; j--) {
      struct event t = events[j];
      events[j] = events[j - 1], events[j - 1] = t;
    }
  return 0;
}

static void quat_yaw(float yaw, float q[4]) {
  q[0] = 0, q[1] = sinf(yaw / 2), q[2] = 0, q[3] = cosf(yaw / 2);
}

/* synthetic motion at time t (seconds since start): head yaws slowly, hands bob */
#define HEAD_YAW_RATE 0.5f
static void synthetic(double t, struct svr_pose pose[SVR_DEV_COUNT]) {
  memset(pose, 0, sizeof(struct svr_pose) * SVR_DEV_COUNT);
  for (int d = 0; d < SVR_DEV_COUNT; d++) {
    pose[d].flags = SVR_POSE_VALID | SVR_POSE_TRACKED | SVR_POSE_VEL;
    quat_yaw(0, pose[d].orientation);
  }
  quat_yaw(HEAD_YAW_RATE * (float)t, pose[SVR_DEV_HEAD].orientation);
  pose[SVR_DEV_HEAD].position[1] = 1.7f;
  pose[SVR_DEV_HEAD].ang_vel[1] = HEAD_YAW_RATE;
  for (int h = 0; h < 2; h++) {
    float x = h ? 0.2f : -0.2f, bob = 0.05f * sinf((float)t * 2.0f), vel = 0.1f * cosf((float)t * 2.0f);
    struct svr_pose *g = &pose[h ? SVR_DEV_RIGHT_GRIP : SVR_DEV_LEFT_GRIP], *a = &pose[h ? SVR_DEV_RIGHT_AIM : SVR_DEV_LEFT_AIM];
    g->position[0] = x, g->position[1] = 1.2f + bob, g->position[2] = -0.3f, g->lin_vel[1] = vel;
    *a = *g;
    a->position[2] = -0.35f;  /* aim sits a little in front of the grip */
  }
}

/* state at frame f: synthetic poses at display time, then script events up to f */
static void state_at(uint64_t f, double t, struct svr_frame_rep *r) {
  synthetic(t, r->pose);
  memset(r->input, 0, sizeof(r->input));
  r->connected = 1;
  static struct svr_pose scripted[SVR_DEV_COUNT];
  static int has_scripted[SVR_DEV_COUNT];
  memset(has_scripted, 0, sizeof(has_scripted));
  for (size_t i = 0; i < n_events && events[i].frame <= f; i++) {
    struct event *e = &events[i];
    if (e->kind == EV_IN) {
      r->input[e->hand][e->id] = e->v[0];
    } else if (e->kind == EV_POSE) {
      struct svr_pose *p = &scripted[e->dev];
      memset(p, 0, sizeof(*p));
      memcpy(p->orientation, e->v, 4 * sizeof(float));
      memcpy(p->position, e->v + 4, 3 * sizeof(float));
      p->flags = SVR_POSE_VALID | SVR_POSE_TRACKED;
      has_scripted[e->dev] = 1;
    } else if (e->kind == EV_VEL) {
      struct svr_pose *p = &scripted[e->dev];
      memcpy(p->lin_vel, e->v, 3 * sizeof(float));
      memcpy(p->ang_vel, e->v + 3, 3 * sizeof(float));
      p->flags |= SVR_POSE_VEL;
    } else if (e->kind == EV_CONN) {
      r->connected = e->v[0] != 0;
    }
  }
  for (int d = 0; d < SVR_DEV_COUNT; d++)
    if (has_scripted[d]) r->pose[d] = scripted[d];
  if (!r->connected)
    for (int d = 0; d < SVR_DEV_COUNT; d++) r->pose[d].flags = 0;
}

/* A synthetic tracked hand in OpenXR joint conventions (XR_EXT_hand_tracking: -Z along each bone toward the tip, +Y out
 * of the back of the hand, X = Y x Z, so the thumb is on +X for the left hand and on -X for the right), relative to the
 * grip pose: the wrist 6 cm behind the grip, fingers forward along -Z. Each knuckle bends toward the palm (-Y) by
 * `bend` radians (thumb: half that). */
static void rot_q(const float q[4], const float v[3], float out[3]) {
  float tx = 2 * (q[1] * v[2] - q[2] * v[1]), ty = 2 * (q[2] * v[0] - q[0] * v[2]), tz = 2 * (q[0] * v[1] - q[1] * v[0]);
  out[0] = v[0] + q[3] * tx + (q[1] * tz - q[2] * ty);
  out[1] = v[1] + q[3] * ty + (q[2] * tx - q[0] * tz);
  out[2] = v[2] + q[3] * tz + (q[0] * ty - q[1] * tx);
}

/* joints first..first+n-1 from `base`; joint k is bent by (start + k) * bend */
static void chain(struct svr_hand_joint *j, int first, int n, const float base[3], float yaw, float bend, int start,
                  const float *len) {
  float p[3] = {base[0], base[1], base[2]};
  for (int k = 0; k < n; k++) {
    /* Ry(yaw) * Rx(-a): the digit turned toward its side, each joint bent further toward the palm */
    float a = -bend * (float)(start + k);
    float cy = cosf(yaw / 2), sy = sinf(yaw / 2), cx = cosf(a / 2), sx = sinf(a / 2);
    float q[4] = {cy * sx, sy * cx, -sy * sx, cy * cx};
    struct svr_hand_joint *o = &j[first + k];
    memcpy(o->orientation, q, sizeof(q));
    memcpy(o->position, p, sizeof(p));
    o->radius = 0.008f;
    if (k + 1 < n) {
      const float along[3] = {0, 0, -len[k]};
      float d[3];
      rot_q(q, along, d);
      for (int i = 0; i < 3; i++) p[i] += d[i];
    }
  }
}

static void fake_hand(int hand, float bend, struct svr_hand_joint j[SVR_HAND_JOINTS]) {
  float side = hand ? -1.0f : 1.0f; /* the thumb's side along x */
  memset(j, 0, sizeof(struct svr_hand_joint) * SVR_HAND_JOINTS);
  j[0].orientation[3] = 1, j[0].position[2] = 0.02f, j[0].radius = 0.01f; /* palm */
  j[1].orientation[3] = 1, j[1].position[2] = 0.06f, j[1].radius = 0.01f; /* wrist */
  const float thumb_len[3] = {0.04f, 0.035f, 0.03f};
  const float thumb_base[3] = {side * 0.02f, -0.01f, 0.05f};
  chain(j, 2, 4, thumb_base, side * 0.6f, bend / 2, 0, thumb_len);
  const float finger_x[4] = {0.022f, 0.004f, -0.014f, -0.03f};
  const float finger_len[4][4] = {{0.065f, 0.04f, 0.025f, 0.02f}, {0.065f, 0.045f, 0.028f, 0.022f},
                                  {0.062f, 0.042f, 0.026f, 0.02f}, {0.058f, 0.032f, 0.02f, 0.018f}};
  for (int f = 0; f < 4; f++) {
    const float base[3] = {side * finger_x[f], 0, 0.055f};
    /* the metacarpal stays straight; the knuckles from the proximal one on bend */
    chain(j, 6 + f * 5, 2, base, 0, 0, 0, finger_len[f]);
    float knuckle[3];
    memcpy(knuckle, j[7 + f * 5].position, sizeof(knuckle));
    chain(j, 7 + f * 5, 4, knuckle, 0, bend, 1, finger_len[f] + 1);
  }
}

/* body tracking: eight trackers at fixed spots of the stage, the head's yaw applied to them */
static int body_on_at(uint64_t f) {
  int on = 0;
  for (size_t i = 0; i < n_events && events[i].frame <= f; i++)
    if (events[i].kind == EV_BODY) on = (int)events[i].v[0]; /* 0 off, 1 on, 2 lost */
  return on;
}

static void fake_body(const struct svr_pose *head, int valid, struct svr_body_rep *r) {
  /* chest, elbows, hips, knees, feet: VRChat's full-body points, standing at 1.7 m */
  static const float spot[SVR_BODY_PARTS][3] = {
      {0, 1.30f, -0.20f},  {0.30f, 1.25f, -0.20f}, {-0.30f, 1.25f, -0.20f}, {0, 0.95f, -0.20f},
      {0.10f, 0.50f, -0.20f}, {-0.10f, 0.50f, -0.20f}, {0.10f, 0.10f, -0.25f}, {-0.10f, 0.10f, -0.25f},
  };
  float q[4] = {head->orientation[0], head->orientation[1], head->orientation[2], head->orientation[3]};
  r->count = SVR_BODY_PARTS;
  for (int part = 0; part < SVR_BODY_PARTS; part++) {
    struct svr_body_tracker *t = &r->tracker[part];
    /* the stage yaw only: the body stays upright while the head turns */
    float yaw = 2.0f * atan2f(q[1], q[3]);
    float s = sinf(yaw), c = cosf(yaw);
    t->part = (uint32_t)part;
    t->flags = valid ? (SVR_POSE_VALID | SVR_POSE_TRACKED) : 0;
    t->position[0] = c * spot[part][0] - s * spot[part][2];
    t->position[1] = spot[part][1];
    t->position[2] = s * spot[part][0] + c * spot[part][2];
    t->orientation[0] = 0, t->orientation[1] = sinf(yaw / 2), t->orientation[2] = 0, t->orientation[3] = cosf(yaw / 2);
  }
}

static int hand_mode_at(uint64_t f, int hand) {
  int mode = HAND_CONTROLLER;
  for (size_t i = 0; i < n_events && events[i].frame <= f; i++)
    if (events[i].kind == EV_HAND && events[i].hand == hand) mode = events[i].id;
  return mode;
}

static void fill_view(float fov[2][4], float *ipd) {
  for (int e = 0; e < 2; e++) {
    /* Quest-3-like asymmetric FOV, mirrored per eye */
    fov[e][0] = e ? -0.785f : -0.942f;
    fov[e][1] = e ? 0.942f : 0.785f;
    fov[e][2] = 0.873f;
    fov[e][3] = -0.873f;
  }
  *ipd = 0.064f;
}

/* --live-view: the frames carry a different view than the hello did (a game that started on the host's standby
 * view, then a headset with its own FOV and IPD connected). The game renders with what the hello reported
 * (GetProjectionRaw, GetEyeToHeadTransform), so its submits must still carry the hello's view. */
static int live_view;
static int pacer;                         /* --pacer N: release every Nth frame (0: every frame, no flags) */
#define PACER_LAG_NS 1000000ll            /* a pacer frame reaches the guest this long after its wake-up */
static void fill_frame_view(float fov[2][4], float *ipd) {
  fill_view(fov, ipd);
  if (!live_view) return;
  for (int e = 0; e < 2; e++) {
    fov[e][0] = e ? -0.698f : -0.942f; /* Meta Quest 3 under WiVRn v26.9 */
    fov[e][1] = e ? 0.942f : 0.698f;
    fov[e][2] = 0.768f;
    fov[e][3] = -0.960f;
  }
  *ipd = 0.068f;
}

static int handle(int fd, const void *buf, size_t n) {
  const struct svr_hdr *h = buf;
  if (n < sizeof(*h) || h->size != n) return -1;
  int64_t period = (int64_t)(1e9 / hz);
  switch (h->op) {
    case SVR_HELLO: {
      const struct svr_hello_req *q = buf;
      struct svr_hello_rep r = {{SVR_HELLO, sizeof(r)}};
      r.version = SVR_VERSION;
      r.connected = 1;
      r.eye_width = 1680, r.eye_height = 1760;
      r.refresh_hz = (float)hz;
      fill_view(r.fov, &r.ipd_m);
      r.profile = profile;
      snprintf(r.name, sizeof(r.name), "fakehost %s", profile == SVR_PROFILE_INDEX ? "Index" : "Touch");
      stats.hellos++;
      if (logf_) fprintf(logf_, "{\"ev\":\"hello\",\"version\":%u,\"pid\":%u,\"app\":\"%.64s\"}\n", q->version, q->pid, q->app_key);
      return send(fd, &r, sizeof(r), MSG_NOSIGNAL) == sizeof(r) ? 0 : -1;
    }
    case SVR_FRAME: {
      const struct svr_frame_req *q = buf;
      struct svr_frame_rep r = {{SVR_FRAME, sizeof(r)}};
      int64_t now = now_ns();
      /* the next frame after the client's last; a client that fell behind skips to the frame whose
       * wake-up is the latest one already passed (frame f wakes at t0 + f * period) */
      uint64_t cur = (uint64_t)((now - t0) / period);
      uint64_t f = q->last_frame_id + 1 > cur ? q->last_frame_id + 1 : cur;
      r.frame_id = f;
      r.predicted_display = t0 + (int64_t)f * period + 2 * period;
      r.wake_up = r.predicted_display - 2 * period;
      if (pacer) {
        /* the pacer's newest frame that has reached the guest; a newer one than the client's is handed out,
         * otherwise a local frame due at the pacer's next wake-up */
        uint64_t p = now - PACER_LAG_NS > t0 ? (uint64_t)((now - PACER_LAG_NS - t0) / (pacer * period)) * pacer : 0;
        if (p > q->last_frame_id) {
          f = p;
          r.flags = SVR_FRAME_FROM_PACER | SVR_FRAME_PACER_LIVE;
          r.wake_up = t0 + (int64_t)f * period;
        } else {
          f = q->last_frame_id + 1;
          r.flags = SVR_FRAME_PACER_LIVE;
          int64_t due = t0 + (int64_t)(p + pacer) * period;
          r.wake_up = due > now ? due : now;
        }
        r.frame_id = f;
        r.predicted_display = r.wake_up + 2 * period;
      }
      r.pose_time = r.predicted_display;
      r.host_now = now;
      r.refresh_hz = (float)hz;
      r.profile = profile;
      fill_frame_view(r.fov, &r.ipd_m);
      state_at(f, (r.predicted_display - t0) * 1e-9, &r);
      hist[f % HIST].frame = f;
      hist[f % HIST].display = r.predicted_display;
      hist[f % HIST].head = r.pose[SVR_DEV_HEAD];
      if (f > stats.frames) stats.frames = (unsigned)f;
      return send(fd, &r, sizeof(r), MSG_NOSIGNAL) == sizeof(r) ? 0 : -1;
    }
    case SVR_SUBMIT: {
      const struct svr_wmtvr_submit *q = &((const struct svr_submit_req *)buf)->info;
      const char *why = NULL;
      uint64_t f = q->frame_id;
      if (hist[f % HIST].frame != f) why = "unknown frame";
      else if (pacer && f % pacer) why = "not a pacer frame (rendered between the pacer's frames)";
      else if (hist[f % HIST].display != (int64_t)q->display_time) why = "display time differs from the frame's";
      else if (!q->eye[0].texture || !q->eye[1].texture) why = "missing eye";
      else {
        /* eye poses: the frame's head orientation; positions straddle the head position by the IPD */
        const struct svr_pose *hp = &hist[f % HIST].head;
        float ipd2 = 0, mid[3];
        for (int i = 0; i < 3; i++) {
          mid[i] = (q->pose[0][4 + i] + q->pose[1][4 + i]) / 2;
          float d = q->pose[1][4 + i] - q->pose[0][4 + i];
          ipd2 += d * d;
        }
        for (int i = 0; i < 4 && !why; i++)
          if (q->pose[0][i] != hp->orientation[i] || q->pose[1][i] != hp->orientation[i]) why = "eye orientation differs from the frame's head";
        for (int i = 0; i < 3 && !why; i++)
          if (fabsf(mid[i] - hp->position[i]) > 1e-5f) why = "eye positions not centred on the frame's head";
        float hello_fov[2][4], hello_ipd;
        fill_view(hello_fov, &hello_ipd);
        if (!why && fabsf(sqrtf(ipd2) - hello_ipd) > 1e-5f) why = "eye separation is not the reported IPD";
        for (int e = 0; e < 2 && !why; e++)
          for (int i = 0; i < 4; i++)
            if (q->fov[e][i] != hello_fov[e][i]) why = "eye FOV is not the reported projection";
      }
      stats.submits++;
      if (why) stats.submit_errors++;
      if (logf_)
        fprintf(logf_,
                "{\"ev\":\"submit\",\"frame\":%llu,\"texture\":[%llu,%llu],\"rect0\":[%u,%u,%u,%u],\"flags\":[%u,%u],"
                "\"slice\":[%u,%u],\"wait\":[%llu,%llu],\"ok\":%s%s%s%s}\n",
                (unsigned long long)f, (unsigned long long)q->eye[0].texture, (unsigned long long)q->eye[1].texture,
                q->eye[0].x, q->eye[0].y, q->eye[0].w, q->eye[0].h, q->eye[0].flags, q->eye[1].flags, q->eye[0].slice,
                q->eye[1].slice, (unsigned long long)q->wait_event, (unsigned long long)q->wait_value,
                why ? "false" : "true", why ? ",\"why\":\"" : "", why ? why : "", why ? "\"" : "");
      struct svr_ack a = {{SVR_SUBMIT, sizeof(a)}, why ? -EINVAL : 0, 0};
      return send(fd, &a, sizeof(a), MSG_NOSIGNAL) == sizeof(a) ? 0 : -1;
    }
    case SVR_HAPTIC: {
      const struct svr_haptic_req *q = buf;
      stats.haptics++;
      if (logf_)
        fprintf(logf_, "{\"ev\":\"haptic\",\"hand\":%u,\"duration\":%.4f,\"frequency\":%.1f,\"amplitude\":%.3f}\n", q->hand,
                q->duration_s, q->frequency, q->amplitude);
      struct svr_ack a = {{SVR_HAPTIC, sizeof(a)}, 0, 0};
      return send(fd, &a, sizeof(a), MSG_NOSIGNAL) == sizeof(a) ? 0 : -1;
    }
    case SVR_HANDS: {
      /* the hands as of the newest frame handed out */
      struct svr_hands_rep r = {{SVR_HANDS, sizeof(r)}};
      r.host_now = now_ns();
      for (int hnd = 0; hnd < 2; hnd++) {
        int mode = hand_mode_at(stats.frames, hnd);
        struct svr_hand *o = &r.hand[hnd];
        o->time = r.host_now;
        if (mode == HAND_CONTROLLER) continue;
        o->flags = SVR_HAND_ACTIVE;
        if (mode == HAND_LOST) continue;
        o->flags |= SVR_HAND_VALID;
        fake_hand(hnd, mode == HAND_FIST ? 80 * (float)M_PI / 180 : 0, o->joint);
      }
      stats.hand_queries++;
      return send(fd, &r, sizeof(r), MSG_NOSIGNAL) == sizeof(r) ? 0 : -1;
    }
    case SVR_BODY: {
      struct svr_body_rep r = {{SVR_BODY, sizeof(r)}};
      r.host_now = now_ns();
      struct svr_pose pose[SVR_DEV_COUNT];
      synthetic((double)((r.host_now - t0) * 1e-9), pose);
      int mode = body_on_at(stats.frames);
      if (mode) {
        r.time = r.host_now;
        fake_body(&pose[SVR_DEV_HEAD], mode == 1, &r);
      }
      stats.body_queries++;
      return send(fd, &r, sizeof(r), MSG_NOSIGNAL) == sizeof(r) ? 0 : -1;
    }
    default:
      return -1;
  }
}

static volatile sig_atomic_t stop;
static void on_signal(int s) { (void)s, stop = 1; }

static void summary(void) {
  if (!logf_) return;
  fprintf(logf_,
          "{\"ev\":\"summary\",\"hellos\":%u,\"frames\":%u,\"submits\":%u,\"submit_errors\":%u,\"haptics\":%u,\"hand_queries\":%u,"
          "\"body_queries\":%u}\n",
          stats.hellos, stats.frames, stats.submits, stats.submit_errors, stats.haptics, stats.hand_queries, stats.body_queries);
  fflush(logf_);
}

int main(int argc, char **argv) {
  const char *sock = NULL, *script = NULL, *log = NULL;
  int once = 0;
  for (int i = 1; i < argc; i++) {
    if (!strcmp(argv[i], "--socket") && i + 1 < argc) sock = argv[++i];
    else if (!strcmp(argv[i], "--script") && i + 1 < argc) script = argv[++i];
    else if (!strcmp(argv[i], "--log") && i + 1 < argc) log = argv[++i];
    else if (!strcmp(argv[i], "--hz") && i + 1 < argc) hz = atof(argv[++i]);
    else if (!strcmp(argv[i], "--profile") && i + 1 < argc) profile = !strcmp(argv[++i], "index") ? SVR_PROFILE_INDEX : SVR_PROFILE_TOUCH;
    else if (!strcmp(argv[i], "--once")) once = 1;
    else if (!strcmp(argv[i], "--live-view")) live_view = 1;
    else if (!strcmp(argv[i], "--pacer") && i + 1 < argc && atoi(argv[i + 1]) >= 2) pacer = atoi(argv[++i]);
    else {
      fprintf(stderr, "usage: vr-fakehost --socket PATH [--script FILE] [--log FILE] [--hz N] [--profile touch|index] [--once] [--live-view] [--pacer N]\n");
      return 2;
    }
  }
  if (!sock || hz <= 0) return fprintf(stderr, "vr-fakehost: --socket required\n"), 2;
  if (script && load_script(script)) return 1;
  if (log && !(logf_ = fopen(log, "w"))) return perror(log), 1;
  if (logf_) setvbuf(logf_, NULL, _IOLBF, 0);

  int ls = socket(AF_UNIX, SOCK_SEQPACKET, 0);
  struct sockaddr_un a = {.sun_family = AF_UNIX};
  strncpy(a.sun_path, sock, sizeof(a.sun_path) - 1);
  unlink(sock);
  if (ls < 0 || bind(ls, (struct sockaddr *)&a, sizeof(a)) || listen(ls, 4)) return perror("vr-fakehost: socket"), 1;
  struct sigaction sa = {.sa_handler = on_signal};
  sigaction(SIGTERM, &sa, NULL);
  sigaction(SIGINT, &sa, NULL);
  t0 = now_ns();
  fprintf(stderr, "vr-fakehost: listening on %s (%.0f Hz, %s, %zu script events)\n", sock, hz,
          profile == SVR_PROFILE_INDEX ? "index" : "touch", n_events);
  while (!stop) {
    int fd = accept(ls, NULL, NULL);
    if (fd < 0) {
      if (errno == EINTR) continue;
      break;
    }
    char buf[4096];
    ssize_t n;
    while (!stop && (n = recv(fd, buf, sizeof(buf), 0)) > 0)
      if (handle(fd, buf, (size_t)n)) {
        fprintf(stderr, "vr-fakehost: bad request (op %u, %zd bytes)\n", ((struct svr_hdr *)buf)->op, n);
        break;
      }
    close(fd);
    if (once) break;
  }
  summary();
  unlink(sock);
  return 0;
}
