/*
 *			GPAC - Multimedia Framework C SDK
 *
 *  This file is part of GPAC / miniSEED filter.
 *
 *  The reader (mseed.c) has no GPAC dependency, see mseed.h.
 */

#include <gpac/filters.h>
#include <gpac/constants.h>
#include <stdlib.h>
#include <string.h>

#include "mseed.h"

typedef struct
{
	GF_FilterPid *ipid, *opid;
} GF_MSeedDecCtx;

/* Announced before the file is read, then corrected: the graph is resolved
 * from the size and the pixel format. */
#define DEFAULT_WIDTH 1280
#define DEFAULT_HEIGHT 680

static void mseeddec_set_size(GF_FilterPid *opid, u32 width, u32 height)
{
	gf_filter_pid_set_property(opid, GF_PROP_PID_WIDTH, &PROP_UINT(width));
	gf_filter_pid_set_property(opid, GF_PROP_PID_HEIGHT, &PROP_UINT(height));
	gf_filter_pid_set_property(opid, GF_PROP_PID_STRIDE, &PROP_UINT(width * 3));
}

static GF_Err mseeddec_configure_pid(GF_Filter *filter, GF_FilterPid *pid, Bool is_remove)
{
	GF_MSeedDecCtx *ctx = (GF_MSeedDecCtx *)gf_filter_get_udta(filter);

	if (is_remove)
	{
		if (ctx->opid)
		{
			gf_filter_pid_remove(ctx->opid);
			ctx->opid = NULL;
		}
		ctx->ipid = NULL;
		return GF_OK;
	}
	if (!gf_filter_pid_check_caps(pid))
		return GF_NOT_SUPPORTED;

	ctx->ipid = pid;
	gf_filter_pid_set_framing_mode(pid, GF_TRUE);

	if (!ctx->opid)
		ctx->opid = gf_filter_pid_new(filter);

	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_STREAM_TYPE, &PROP_UINT(GF_STREAM_VISUAL));
	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_CODECID, &PROP_UINT(GF_CODECID_RAW));
	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_PIXFMT, &PROP_UINT(GF_PIXEL_RGB));
	mseeddec_set_size(ctx->opid, DEFAULT_WIDTH, DEFAULT_HEIGHT);

	return GF_OK;
}

static GF_Err mseeddec_error(int err)
{
	const char *why = err == MSEED_ERR_MEMORY ? "Not enough memory" : err == MSEED_ERR_EMPTY ? "No samples that are read in this file" : "Truncated or damaged file";
	GF_LOG(GF_LOG_ERROR, GF_LOG_CODEC, ("[MSeedDec] %s\n", why));
	return err == MSEED_ERR_MEMORY ? GF_OUT_OF_MEM : err == MSEED_ERR_BITSTREAM ? GF_NON_COMPLIANT_BITSTREAM : GF_NOT_SUPPORTED;
}

static GF_Err mseeddec_process(GF_Filter *filter)
{
	GF_FilterPacket *pck, *dst_pck = NULL;
	const u8 *data;
	u8 *output;
	u32 size;
	unsigned char *rgb = NULL;
	unsigned int width = 0, height = 0;
	int err;
	GF_MSeedDecCtx *ctx = (GF_MSeedDecCtx *)gf_filter_get_udta(filter);

	pck = gf_filter_pid_get_packet(ctx->ipid);
	if (!pck)
	{
		if (gf_filter_pid_is_eos(ctx->ipid))
		{
			gf_filter_pid_set_eos(ctx->opid);
			return GF_EOS;
		}
		return GF_OK;
	}
	data = gf_filter_pck_get_data(pck, &size);
	if (!data)
	{
		gf_filter_pid_drop_packet(ctx->ipid);
		return GF_IO_ERR;
	}

	err = mseed_draw(data, size, &rgb, &width, &height);
	gf_filter_pid_drop_packet(ctx->ipid);
	if (err == MSEED_OK)
	{
		mseeddec_set_size(ctx->opid, width, height);
		dst_pck = gf_filter_pck_new_alloc(ctx->opid, width * height * 3, &output);
		if (dst_pck)
			memcpy(output, rgb, (size_t)width * height * 3);
		else
			err = MSEED_ERR_MEMORY;
		free(rgb);
	}
	if (err != MSEED_OK)
	{
		if (dst_pck)
			gf_filter_pck_discard(dst_pck);
		return mseeddec_error(err);
	}

	gf_filter_pck_set_cts(dst_pck, 0);
	gf_filter_pck_set_sap(dst_pck, GF_FILTER_SAP_1);
	gf_filter_pck_send(dst_pck);

	gf_filter_pid_set_eos(ctx->opid);
	return GF_EOS;
}

/* No MIME type here: a filter that has some is only given the files that come with
 * one of them, and web servers have types of their own for these. */
static const GF_FilterCapability MSeedDecCaps[] =
	{
		CAP_UINT(GF_CAPS_INPUT, GF_PROP_PID_STREAM_TYPE, GF_STREAM_FILE),
		CAP_STRING(GF_CAPS_INPUT, GF_PROP_PID_FILE_EXT, "mseed|miniseed|mseed2|mseed3|ms3"),
		CAP_UINT(GF_CAPS_OUTPUT, GF_PROP_PID_STREAM_TYPE, GF_STREAM_VISUAL),
		CAP_UINT(GF_CAPS_OUTPUT, GF_PROP_PID_CODECID, GF_CODECID_RAW),
};

GF_FilterRegister MSeedDecRegister = {
	.name = "mseeddec",
	GF_FS_SET_DESCRIPTION("miniSEED viewer")
		GF_FS_SET_HELP("This filter draws the records of seismometers (miniSEED 2 and 3) as one picture: the curve of each channel, one above the other, on the same time.")
			.private_size = sizeof(GF_MSeedDecCtx),
	SETCAPS(MSeedDecCaps),
	.configure_pid = mseeddec_configure_pid,
	.process = mseeddec_process,
};

const GF_FilterRegister *EMSCRIPTEN_KEEPALIVE mseeddec_register(GF_FilterSession *session)
{
	return &MSeedDecRegister;
}

#include "filter_register.h"
__attribute__((constructor))
void register_mseeddec(void) {
    gf_filter_auto_register("mseeddec", mseeddec_register);
}
