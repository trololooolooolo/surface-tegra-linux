#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0
# Edits a Linux source tree; the inserted code is GPL-2.0.
"""tegra-video (Tegra20/114 VI): only one stream per VI output at a time; a second one gets -EBUSY.

tegra20.c picks the VI memory output by data type, not by channel: every Bayer (RAW8/RAW10) stream
programs TEGRA_VI_OUT_2's buffer address, frame size and stride registers.  With both Surface 2 sensors
streaming (CSI-A rear 1296x972, CSI-B front 1160x772) the two capture kthreads overwrite each other's
registers: frames land in the other channel's buffers with the wrong size (the rear frame is 728 KB
larger than a front buffer, i.e. it overruns into foreign memory).  Seen on Android boot 51: "mw ack
syncpt timeout" on video1, DQBUF errors, and seconds later SIGSEGVs in systemui, the camera app and
system_server (Android restarted).  Fix: tegra20_vi_start_streaming() claims the output it will use;
a channel that finds it claimed fails STREAMON with -EBUSY (s2cam retries once a second), the claim is
dropped in stop_streaming and on every start error path.
Idempotent. Usage: <script> <kernel tree>"""
import sys, os

p = os.path.join(sys.argv[1], 'drivers/staging/media/tegra-video/tegra20.c')
s = open(p).read()
if 'tegra20_vi_out_claim' in s:
    print("tegra20 vi one stream per output: already applied")
    sys.exit(0)

def rep(a, b, n=1):
    global s
    assert s.count(a) == n, (a, s.count(a))
    s = s.replace(a, b)

# helpers before start_streaming
rep("""static int tegra20_vi_start_streaming(struct vb2_queue *vq, u32 count)
{
	struct tegra_vi_channel *chan = vb2_get_drv_priv(vq);
	struct media_pipeline *pipe = &chan->video.pipe;
	int err;

	err = video_device_pipeline_start(&chan->video, pipe);
	if (err)
		goto error_pipeline_start;
""", """/* VI memory outputs in use: both raw sensors share TEGRA_VI_OUT_2's registers */
static atomic_t tegra20_vi_out_busy[2];

static enum tegra_vi_out tegra20_vi_out_of(struct tegra_vi_channel *chan)
{
	u32 dt = chan->fmtinfo->img_dt;

	return (dt == TEGRA_IMAGE_DT_RAW8 || dt == TEGRA_IMAGE_DT_RAW10) ? TEGRA_VI_OUT_2 : TEGRA_VI_OUT_1;
}

static bool tegra20_vi_out_claim(struct tegra_vi_channel *chan)
{
	return atomic_cmpxchg(&tegra20_vi_out_busy[tegra20_vi_out_of(chan)], 0, 1) == 0;
}

static void tegra20_vi_out_release(struct tegra_vi_channel *chan)
{
	atomic_set(&tegra20_vi_out_busy[tegra20_vi_out_of(chan)], 0);
}

static int tegra20_vi_start_streaming(struct vb2_queue *vq, u32 count)
{
	struct tegra_vi_channel *chan = vb2_get_drv_priv(vq);
	struct media_pipeline *pipe = &chan->video.pipe;
	int err;

	if (!tegra20_vi_out_claim(chan)) {
		dev_warn_ratelimited(&chan->video.dev,
				     "VI output in use by another channel, stream refused\\n");
		err = -EBUSY;
		goto error_busy;
	}

	err = video_device_pipeline_start(&chan->video, pipe);
	if (err)
		goto error_pipeline_start;
""")
rep("""error_pipeline_start:
	tegra_channel_release_buffers(chan, VB2_BUF_STATE_QUEUED);

	return err;
}

static void tegra20_vi_stop_streaming(struct vb2_queue *vq)""", """error_pipeline_start:
	tegra20_vi_out_release(chan);
error_busy:
	tegra_channel_release_buffers(chan, VB2_BUF_STATE_QUEUED);

	return err;
}

static void tegra20_vi_stop_streaming(struct vb2_queue *vq)""")
rep("""	tegra_channel_release_buffers(chan, VB2_BUF_STATE_ERROR);
	tegra_channel_set_stream(chan, false);
	video_device_pipeline_stop(&chan->video);
}
""", """	tegra_channel_release_buffers(chan, VB2_BUF_STATE_ERROR);
	tegra_channel_set_stream(chan, false);
	video_device_pipeline_stop(&chan->video);
	tegra20_vi_out_release(chan);
}
""")
open(p, 'w').write(s)
print("tegra20 vi one stream per output: applied")
