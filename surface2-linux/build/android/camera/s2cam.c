/*
 * s2cam - Surface 2 camera bridge for Android's external (UVC-style) camera HAL.
 *
 * The sensors (rear OV5693, front AR0330) deliver raw 10-bit Bayer through the staging tegra-video
 * VI, which stores each pixel as a 16-bit word holding a 14-bit value split 7+7 bits. Android 13's
 * external camera provider accepts only MJPEG (and Z16 depth). This program runs in the sidecar:
 *   sensor /dev/videoN (BG10/BA10) -> unpack, black level, 2x2-bin demosaic, AWB, gamma
 *   -> JPEG (libturbojpeg) -> v4l2loopback output /dev/videoM (MJPEG), which the HAL opens.
 * It streams the sensor only while a client has the loopback node open (v4l2loopback's
 * V4L2_EVENT_PRI_CLIENT_USAGE), with a simple auto exposure on the sensor's exposure/gain.
 * The VI's contiguous DMA buffers are requested once at start-up and kept for the lifetime of the
 * process: later in an Android session CMA allocations of that size fail (-EBUSY), see camera.md.
 *
 * Usage: s2cam -i /dev/video1 -o /dev/video10 -w 1296 -h 972 -b BGGR [-W 640 -H 480] [-q 85] [-f 15] [-v]
 *   -w/-h sensor mode, -W/-H output size (centre crop of the half-resolution binned image)
 * Build (on the tablet's Ubuntu): gcc -O2 -mfpu=neon -o s2cam s2cam.c -lturbojpeg -lpthread
 */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <linux/videodev2.h>
#include <poll.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <time.h>
#include <turbojpeg.h>
#include <unistd.h>

/* from v4l2loopback.c (0.15.x) */
#define V4L2_EVENT_PRI_CLIENT_USAGE (V4L2_EVENT_PRIVATE_START + 0x08E00000 + 1)
struct v4l2_event_client_usage { uint32_t count; };

#define NBUF 3
static int verbose, rot180, mirror;
static volatile sig_atomic_t stop;
static void onsig(int s) { (void)s; stop = 1; }
#define LOG(...) do { fprintf(stderr, "s2cam: " __VA_ARGS__); fputc('\n', stderr); } while (0)

static int xioctl(int fd, unsigned long req, void *arg)
{
	int r;
	do r = ioctl(fd, req, arg); while (r < 0 && errno == EINTR);
	return r;
}
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }

static int get_ctrl(int fd, uint32_t id, struct v4l2_queryctrl *q, int *val)
{
	struct v4l2_control c = { .id = id };
	memset(q, 0, sizeof(*q)); q->id = id;
	if (xioctl(fd, VIDIOC_QUERYCTRL, q) < 0 || (q->flags & V4L2_CTRL_FLAG_DISABLED)) return -1;
	if (xioctl(fd, VIDIOC_G_CTRL, &c) < 0) return -1;
	*val = c.value; return 0;
}
static void set_ctrl(int fd, uint32_t id, int v) { struct v4l2_control c = { .id = id, .value = v }; xioctl(fd, VIDIOC_S_CTRL, &c); }

int main(int argc, char **argv)
{
	const char *in = "/dev/video1", *out = "/dev/video10", *order = "BGGR";
	int W = 1296, H = 972, OW = 0, OH = 0, quality = 85, maxfps = 15, opt;
	while ((opt = getopt(argc, argv, "i:o:w:h:W:H:b:q:f:vrm")) != -1) switch (opt) {
		case 'W': OW = atoi(optarg) & ~15; break; case 'H': OH = atoi(optarg) & ~15; break;
		case 'i': in = optarg; break;      case 'o': out = optarg; break;
		case 'w': W = atoi(optarg); break; case 'h': H = atoi(optarg); break;
		case 'b': order = optarg; break;   case 'q': quality = atoi(optarg); break;
		case 'f': maxfps = atoi(optarg); break; case 'v': verbose = 1; break;
		case 'r': rot180 = 1; break; case 'm': mirror = 1; break;  /* -m: swap left and right */      /* sensor mounted upside down: rotate the output by 180 degrees */
		default: fprintf(stderr, "usage: %s -i in -o out -w W -h H -b BGGR|GRBG [-q Q] [-f fps] [-r] [-m] [-v]\n", argv[0]); return 2;
	}
	signal(SIGTERM, onsig); signal(SIGINT, onsig); signal(SIGPIPE, SIG_IGN);
	if (OW <= 0 || OW > W / 2) OW = W / 2;   /* 2x2 binning, then centre crop */
	if (OH <= 0 || OH > H / 2) OH = H / 2;
	const int X0 = (W / 2 - OW) / 2, Y0 = (H / 2 - OH) / 2;
	int ri = -1, bi = -1, gi[2], ng = 0;
	for (int i = 0; i < 4; i++) { char c = order[i]; if (c == 'R') ri = i; else if (c == 'B') bi = i; else if (ng < 2) gi[ng++] = i; }
	if (ri < 0 || bi < 0 || ng != 2) { LOG("bad Bayer order %s", order); return 2; }

	/* ---- sensor: format + buffers, kept for the whole run */
	int fi = open(in, O_RDWR);
	if (fi < 0) { LOG("open %s: %m", in); return 1; }
	struct v4l2_format f = { .type = V4L2_BUF_TYPE_VIDEO_CAPTURE };
	xioctl(fi, VIDIOC_G_FMT, &f);
	f.fmt.pix.width = W; f.fmt.pix.height = H;
	if (xioctl(fi, VIDIOC_S_FMT, &f) < 0) { LOG("S_FMT %s: %m", in); return 1; }
	if ((int)f.fmt.pix.width != W || (int)f.fmt.pix.height != H) { LOG("sensor gave %ux%u", f.fmt.pix.width, f.fmt.pix.height); return 1; }
	const int stride = f.fmt.pix.bytesperline / 2;
	struct v4l2_requestbuffers rb = { .count = NBUF, .type = V4L2_BUF_TYPE_VIDEO_CAPTURE, .memory = V4L2_MEMORY_MMAP };
	if (xioctl(fi, VIDIOC_REQBUFS, &rb) < 0 || rb.count < 2) { LOG("REQBUFS %s: %m", in); return 1; }
	void *bufs[NBUF]; size_t blen[NBUF];
	for (unsigned i = 0; i < rb.count; i++) {
		struct v4l2_buffer b = { .index = i, .type = V4L2_BUF_TYPE_VIDEO_CAPTURE, .memory = V4L2_MEMORY_MMAP };
		if (xioctl(fi, VIDIOC_QUERYBUF, &b) < 0) { LOG("QUERYBUF: %m"); return 1; }
		blen[i] = b.length;
		bufs[i] = mmap(NULL, b.length, PROT_READ | PROT_WRITE, MAP_SHARED, fi, b.m.offset);
		if (bufs[i] == MAP_FAILED) { LOG("mmap: %m"); return 1; }
	}
	LOG("%s %dx%d %s, %u buffers of %zu bytes held; output %s MJPEG %dx%d", in, W, H, order, rb.count, blen[0], out, OW, OH);

	struct v4l2_queryctrl qe, qg; int exp = 0, gain = 0;
	int has_exp = get_ctrl(fi, V4L2_CID_EXPOSURE, &qe, &exp) == 0;
	int has_gain = get_ctrl(fi, V4L2_CID_ANALOGUE_GAIN, &qg, &gain) == 0;

	/* ---- loopback output; test mode: an output path outside /dev gets one JPEG after 30 frames */
	const int test = strncmp(out, "/dev/", 5) != 0;
	int fo = test ? open(out, O_WRONLY | O_CREAT | O_TRUNC, 0644) : open(out, O_RDWR);
	if (fo < 0) { LOG("open %s: %m", out); return 1; }
	const size_t jmax = tjBufSize(OW, OH, TJSAMP_420);
	struct v4l2_format of = { .type = V4L2_BUF_TYPE_VIDEO_OUTPUT };
	of.fmt.pix.width = OW; of.fmt.pix.height = OH; of.fmt.pix.pixelformat = V4L2_PIX_FMT_MJPEG;
	/* the HAL rejects sizeimage > w*h*2 (configureV4l2StreamLocked); JPEGs are far smaller */
	const size_t jlim = (size_t)OW * OH * 3 / 2;
	of.fmt.pix.field = V4L2_FIELD_NONE; of.fmt.pix.sizeimage = jlim; of.fmt.pix.colorspace = V4L2_COLORSPACE_SRGB;
	if (!test && xioctl(fo, VIDIOC_S_FMT, &of) < 0) { LOG("S_FMT %s: %m", out); return 1; }
	struct v4l2_streamparm sp = { .type = V4L2_BUF_TYPE_VIDEO_OUTPUT };
	sp.parm.output.timeperframe.numerator = 1; sp.parm.output.timeperframe.denominator = maxfps;
	xioctl(fo, VIDIOC_S_PARM, &sp);
	struct v4l2_event_subscription sub = { .type = V4L2_EVENT_PRI_CLIENT_USAGE };
	int have_events = !test && xioctl(fo, VIDIOC_SUBSCRIBE_EVENT, &sub) == 0;
	if (!have_events && !test) LOG("no client-usage events (%m): streaming all the time");

	uint8_t *rgb = malloc((size_t)OW * OH * 3), *jpg = tjAlloc(jmax);
	uint16_t *line = malloc((size_t)stride * 2 * 2);
	tjhandle tj = tjInitCompress();
	uint8_t lut[1024];
	for (int i = 0; i < 1024; i++) { double x = i / 1023.0; lut[i] = (uint8_t)(255.0 * (x < 0.0031308 ? 12.92 * x : 1.055 * __builtin_pow(x, 1 / 2.4) - 0.055) + 0.5); }
	/* a still frame for clients that read before the sensor is running: mid grey */
	memset(rgb, 128, (size_t)OW * OH * 3);
	unsigned long jl = jmax;
	tjCompress2(tj, rgb, OW, 0, OH, TJPF_RGB, &jpg, &jl, TJSAMP_420, quality, TJFLAG_NOREALLOC);
	if (!test && write(fo, jpg, jl) < 0) LOG("write grey: %m");

	int clients = have_events ? 0 : 1, streaming = 0, errors = 0;
	float wb[3] = { 1, 1, 1 }; int black = 42;
	long frames = 0; double t0 = now(), tlast = 0;
	while (!stop) {
		if (have_events) {
			struct pollfd p = { .fd = fo, .events = POLLPRI };
			if (poll(&p, 1, streaming ? 0 : 500) > 0 && (p.revents & POLLPRI)) {
				struct v4l2_event ev;   /* blocking fd: DQEVENT only while events are pending */
				do {
					if (xioctl(fo, VIDIOC_DQEVENT, &ev) < 0) break;
					if (ev.type == V4L2_EVENT_PRI_CLIENT_USAGE) {
						clients = ((struct v4l2_event_client_usage *)ev.u.data)->count;
						if (verbose) LOG("clients=%d", clients);
					}
				} while (ev.pending > 0);
			}
		}
		if (clients > 0 && !streaming) {
			for (unsigned i = 0; i < rb.count; i++) {
				struct v4l2_buffer b = { .index = i, .type = V4L2_BUF_TYPE_VIDEO_CAPTURE, .memory = V4L2_MEMORY_MMAP };
				xioctl(fi, VIDIOC_QBUF, &b);
			}
			int t = V4L2_BUF_TYPE_VIDEO_CAPTURE;
			if (xioctl(fi, VIDIOC_STREAMON, &t) < 0) { LOG("STREAMON: %m"); sleep(1); continue; }
			streaming = 1; frames = 0; t0 = now(); LOG("streaming (clients=%d)", clients);
		} else if (clients == 0 && streaming) {
			int t = V4L2_BUF_TYPE_VIDEO_CAPTURE;
			xioctl(fi, VIDIOC_STREAMOFF, &t); streaming = 0;
			LOG("stopped after %ld frames, %.1f fps", frames, frames / (now() - t0 + 1e-9));
		}
		if (!streaming) { if (!have_events) usleep(200000); continue; }

		struct pollfd pi = { .fd = fi, .events = POLLIN };
		if (poll(&pi, 1, 2000) <= 0) { LOG("sensor timeout"); continue; }
		struct v4l2_buffer b = { .type = V4L2_BUF_TYPE_VIDEO_CAPTURE, .memory = V4L2_MEMORY_MMAP };
		if (xioctl(fi, VIDIOC_DQBUF, &b) < 0) {     /* VI error (syncpt timeout...): restart the stream */
			LOG("DQBUF: %m, restarting the sensor stream");
			int t = V4L2_BUF_TYPE_VIDEO_CAPTURE;
			xioctl(fi, VIDIOC_STREAMOFF, &t); streaming = 0;
			if (++errors > 5) { LOG("too many errors, giving up"); return 1; }
			sleep(1); continue;
		}
		errors = 0;
		double t = now();
		if (maxfps > 0 && t - tlast < 1.0 / maxfps - 0.004) { xioctl(fi, VIDIOC_QBUF, &b); continue; }
		tlast = t;
		/* demosaic by 2x2 binning; buffer memory is write-combined (uncached): copy rows first */
		const uint16_t *src = bufs[b.index];
		uint64_t sum[3] = { 0, 0, 0 }; unsigned hist_hi = 0, lo = 1023;
		for (int y = 0; y < OH; y++) {
			memcpy(line, src + (size_t)(2 * (y + Y0)) * stride + 2 * X0, (size_t)stride * 2 * 2 - 4 * X0 * 2);
			const int xrev = rot180 ^ mirror;
			uint8_t *o = rgb + ((size_t)(rot180 ? OH - 1 - y : y) * OW + (xrev ? OW - 1 : 0)) * 3;
			const int ostep = xrev ? -3 : 3;
			for (int x = 0; x < OW; x++) {
				int v[4];
				uint16_t w0 = line[2 * x], w1 = line[2 * x + 1], w2 = line[stride + 2 * x], w3 = line[stride + 2 * x + 1];
				v[0] = ((((w0 >> 8) & 0x7f) << 7) | (w0 & 0x7f)) >> 4;
				v[1] = ((((w1 >> 8) & 0x7f) << 7) | (w1 & 0x7f)) >> 4;
				v[2] = ((((w2 >> 8) & 0x7f) << 7) | (w2 & 0x7f)) >> 4;
				v[3] = ((((w3 >> 8) & 0x7f) << 7) | (w3 & 0x7f)) >> 4;
				int r = v[ri] - black, g = ((v[gi[0]] + v[gi[1]]) >> 1) - black, bl = v[bi] - black;
				if (r < 0) r = 0; if (g < 0) g = 0; if (bl < 0) bl = 0;
				if (v[gi[0]] < (int)lo) lo = v[gi[0]];
				if (((x | y) & 7) == 0) { sum[0] += r; sum[1] += g; sum[2] += bl; if (g > 900) hist_hi++; }
				int R = r * wb[0], G = g * wb[1], B = bl * wb[2];
				o[0] = lut[R > 1023 ? 1023 : R]; o[1] = lut[G > 1023 ? 1023 : G]; o[2] = lut[B > 1023 ? 1023 : B];
				o += ostep;
			}
		}
		xioctl(fi, VIDIOC_QBUF, &b);
		/* grey-world AWB (slow), black level from the darkest green, auto exposure on mean green */
		unsigned n = ((OW + 7) / 8) * ((OH + 7) / 8);
		double mr = (double)sum[0] / n + 1, mg = (double)sum[1] / n + 1, mb = (double)sum[2] / n + 1;
		wb[0] = 0.9f * wb[0] + 0.1f * (float)(mg / mr); wb[2] = 0.9f * wb[2] + 0.1f * (float)(mg / mb); wb[1] = 1;
		if (lo < 200) black = (black * 7 + (int)lo) / 8;
		if ((frames & 3) == 0 && (has_exp || has_gain)) {
			double target = 180, err = target / (mg * wb[1] + 1);
			if (hist_hi > n / 20) err = 0.7;
			if (err > 1.15 || err < 0.87) {
				if (err > 1) {          /* brighter: exposure first, then gain */
					if (has_exp && exp < qe.maximum) { exp = exp * (err > 2 ? 2 : err); if (exp > qe.maximum) exp = qe.maximum; set_ctrl(fi, V4L2_CID_EXPOSURE, exp); }
					else if (has_gain && gain < qg.maximum) { gain = gain * (err > 1.5 ? 1.5 : err) + 1; if (gain > qg.maximum) gain = qg.maximum; set_ctrl(fi, V4L2_CID_ANALOGUE_GAIN, gain); }
				} else {                /* darker: gain first, then exposure */
					if (has_gain && gain > qg.minimum) { gain = gain * err; if (gain < qg.minimum) gain = qg.minimum; set_ctrl(fi, V4L2_CID_ANALOGUE_GAIN, gain); }
					else if (has_exp && exp > qe.minimum) { exp = exp * err; if (exp < qe.minimum) exp = qe.minimum; set_ctrl(fi, V4L2_CID_EXPOSURE, exp); }
				}
			}
		}
		jl = jmax;
		if (tjCompress2(tj, rgb, OW, 0, OH, TJPF_RGB, &jpg, &jl, TJSAMP_420, quality, TJFLAG_NOREALLOC | TJFLAG_FASTDCT) == 0)
			if (!test && jl <= jlim && write(fo, jpg, jl) < 0 && verbose) LOG("write: %m");
		frames++;
		if (test && frames == 30) {
			if (write(fo, jpg, jl) < 0) LOG("write %s: %m", out);
			LOG("test: wrote %s (%lu bytes), exp %d gain %d mean g %.0f", out, jl, exp, gain, mg);
			stop = 1;
		}
		if (verbose && frames % 30 == 0)
			LOG("%ld frames %.1f fps, %.1f ms/frame, mean g %.0f black %d wb %.2f/%.2f exp %d gain %d, jpeg %lu B",
			    frames, frames / (now() - t0), (now() - t) * 1000, mg, black, wb[0], wb[2], exp, gain, jl);
	}
	if (streaming) { int t = V4L2_BUF_TYPE_VIDEO_CAPTURE; xioctl(fi, VIDIOC_STREAMOFF, &t); }
	LOG("exit");
	return 0;
}
