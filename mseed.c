/*
 *  miniSEED - see mseed.h. C library only.
 *
 *  A file is a series of records. Each says of which channel it is, when it starts, and
 *  has some samples; those of several channels are often mixed.
 */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mseed.h"
#include "plot.h"

/* ---- records ---- */

static uint32_t rd(const uint8_t *p, int n, int big)
{
	uint32_t v = 0;
	int i;
	for (i = 0; i < n; i++)
		v = v << 8 | p[big ? i : n - 1 - i];
	return v;
}

static double rd_float(const uint8_t *p, int big)
{
	const uint32_t u = rd(p, 4, big);
	float f;
	memcpy(&f, &u, 4);
	return f;
}

static double rd_double(const uint8_t *p, int big)
{
	const uint64_t a = rd(p, 4, big), b = rd(p + 4, 4, big), u = big ? a << 32 | b : b << 32 | a;
	double d;
	memcpy(&d, &u, 8);
	return d;
}

/* Seconds since 1970 of the start of a day of a year */
static double day(int year, int of_year)
{
	const int y = year - 1;
	return ((double)y * 365 + y / 4 - y / 100 + y / 400 - 719162 + of_year - 1) * 86400.0;
}

static void add_id(char *id, const uint8_t *p, int n, int last)
{
	size_t l = strlen(id);
	for (; n-- > 0; p++)
		if (*p > 32 && *p < 127 && l < 62)
			id[l++] = (char)*p;
	if (!last)
		id[l++] = '.';
	id[l] = 0;
}

static int is_v2(const uint8_t *p, size_t left)
{
	int i;
	if (left < 48 || !strchr("DRQM", p[6]) || !p[6] || (p[7] != ' ' && p[7]))
		return 0;
	for (i = 0; i < 6; i++)
		if ((p[i] < '0' || p[i] > '9') && p[i] != ' ' && p[i])
			return 0;
	return p[24] < 24 && p[25] < 60 && p[26] < 61;
}

static int record_v2(const uint8_t *p, size_t left, Record *r)
{
	size_t at, next, rounds = 0;
	int factor, multiplier;
	double micro = 0, rate = 0;
	r->big = rd(p + 20, 2, 1) >= 1900 && rd(p + 20, 2, 1) <= 2100;
	if (!r->big && (rd(p + 20, 2, 0) < 1900 || rd(p + 20, 2, 0) > 2100))
		return 0;
	add_id(r->id, p + 18, 2, 0);
	add_id(r->id, p + 8, 5, 0);
	add_id(r->id, p + 13, 2, 0);
	add_id(r->id, p + 15, 3, 1);
	r->count = rd(p + 30, 2, r->big);
	factor = (int16_t)rd(p + 32, 2, r->big);
	multiplier = (int16_t)rd(p + 34, 2, r->big);
	if (factor && multiplier)
		r->rate = (factor > 0 ? factor : -1.0 / factor) * (multiplier > 0 ? multiplier : -1.0 / multiplier);
	r->encoding = 10; /* what old files without a blockette 1000 have */
	at = rd(p + 46, 2, r->big);
	{
		const int samples_big = r->big;
		int data_big = samples_big;
		while (at >= 46 && at + 8 <= left && rounds++ < 32)
		{
			const uint32_t what = rd(p + at, 2, r->big);
			next = rd(p + at + 2, 2, r->big);
			if (what == 1000)
			{
				r->encoding = p[at + 4];
				data_big = p[at + 5] != 0;
				if (p[at + 6] >= 6 && p[at + 6] < 26)
					r->size = (size_t)1 << p[at + 6];
			}
			else if (what == 1001)
				micro = (int8_t)p[at + 5];
			else if (what == 100)
				rate = rd_float(p + at + 4, r->big);
			if (next <= at)
				break;
			at = next;
		}
		at = rd(p + 44, 2, r->big);
		r->start = day((int)rd(p + 20, 2, r->big), (int)rd(p + 22, 2, r->big)) + p[24] * 3600.0 + p[25] * 60.0 + p[26] + rd(p + 28, 2, r->big) * 1e-4 + micro * 1e-6;
		if (!(p[36] & 2))
			r->start += (int32_t)rd(p + 40, 4, r->big) * 1e-4;
		r->big = data_big;
	}
	if (rate > 0)
		r->rate = rate;
	if (!r->size)
	{
		/* up to the next record */
		for (r->size = 128; r->size < left && !is_v2(p + r->size, left - r->size); r->size *= 2)
			;
	}
	if (r->size > left)
		r->size = left;
	if (at < 48 || at > r->size)
	{
		at = r->size;
		r->count = 0;
	}
	r->data = p + at;
	r->data_size = r->size - at;
	return 1;
}

static int record_v3(const uint8_t *p, size_t left, Record *r)
{
	const size_t id = p[33], extra = rd(p + 34, 2, 0), data = rd(p + 36, 4, 0);
	const uint8_t *s = p + 40;
	size_t n = id;
	if (id > left - 40 || extra > left - 40 - id || data > left - 40 - id - extra)
		return 0;
	r->size = 40 + id + extra + data;
	r->data = p + 40 + id + extra;
	r->data_size = data;
	if (n > 5 && !memcmp(s, "FDSN:", 5))
	{
		s += 5;
		n -= 5;
	}
	add_id(r->id, s, (int)n, 1);
	/* NET_STA_LOC_B_S_SS: the three parts of the channel go together */
	{
		size_t to = 0;
		int parts = 0;
		for (n = 0; r->id[n]; n++)
			if (r->id[n] != '_')
				r->id[to++] = r->id[n];
			else if (++parts <= 3)
				r->id[to++] = '.';
		r->id[to] = 0;
	}
	r->encoding = p[15];
	r->big = p[15] == 10 || p[15] == 11;
	r->rate = rd_double(p + 16, 0);
	if (r->rate < 0)
		r->rate = -1 / r->rate;
	r->count = rd(p + 24, 4, 0);
	r->start = day((int)rd(p + 8, 2, 0), (int)rd(p + 10, 2, 0)) + p[12] * 3600.0 + p[13] * 60.0 + p[14] + rd(p + 4, 4, 0) * 1e-9;
	return 1;
}

int mseed_record(const uint8_t *p, size_t left, Record *r)
{
	size_t most;
	memset(r, 0, sizeof(*r));
	if (left >= 40 && p[0] == 'M' && p[1] == 'S' && p[2] == 3 && p[12] < 24 && p[13] < 60 && p[14] < 61)
	{
		if (!record_v3(p, left, r))
			return 0;
	}
	else if (!is_v2(p, left) || !record_v2(p, left, r))
		return 0;
	/* seven differences in four bytes at most */
	most = r->data_size;
	switch (r->encoding)
	{
	case 1: case 14: case 15: case 16: case 30: case 32: most /= 2; break;
	case 13: most /= 3; break;
	case 3: case 4: most /= 4; break;
	case 5: most /= 8; break;
	case 10: break;
	case 11: most = most / 4 * 7; break;
	default: most = 0;
	}
	if (r->count > most)
		r->count = (uint32_t)most;
	/* a century for a record is damage */
	if (!(r->rate > 0) || !(r->rate < 1e9) || !(r->count / r->rate < 3.2e9))
		r->count = 0;
	return 1;
}

static uint32_t steim(const Record *r, double *out)
{
	const size_t frames = r->data_size / 64;
	uint32_t n = 0;
	int32_t v = 0;
	size_t f;
	int w, k;
	for (f = 0; f < frames; f++)
	{
		const uint8_t *p = r->data + f * 64;
		const uint32_t codes = rd(p, 4, r->big);
		for (w = 1; w < 16; w++)
		{
			uint32_t x = rd(p + 4 * w, 4, r->big);
			int code = (int)(codes >> (30 - 2 * w)) & 3, many = 0, bits = 0;
			if (!f && w == 1)
				v = (int32_t)x; /* the first sample */
			if ((!f && w < 3) || !code)
				continue;
			if (code == 1)
			{
				/* bytes are in the same order in both kinds of files */
				x = rd(p + 4 * w, 4, 1);
				many = 4;
				bits = 8;
			}
			else if (r->encoding == 10)
			{
				many = code == 2 ? 2 : 1;
				bits = 32 / many;
				if (many == 2 && !r->big)
					x = x << 16 | x >> 16;
			}
			else
			{
				static const int counts[2][4] = {{0, 1, 2, 3}, {5, 6, 7, 0}}, sizes[2][4] = {{0, 30, 15, 10}, {6, 5, 4, 0}};
				many = counts[code - 2][x >> 30];
				bits = sizes[code - 2][x >> 30];
			}
			for (k = many - 1; k >= 0; k--)
			{
				/* differences; the first is with the record before */
				uint32_t d = bits == 32 ? x : x >> (k * bits) & ((1u << bits) - 1);
				if (bits < 32 && d >> (bits - 1))
					d |= ~0u << bits;
				if (n)
					v = (int32_t)((uint32_t)v + d);
				if (n == r->count)
					return n;
				out[n++] = v;
			}
		}
	}
	return n;
}

uint32_t mseed_samples(const Record *r, double *out)
{
	const uint8_t *p = r->data;
	uint32_t i;
	if (r->encoding == 10 || r->encoding == 11)
		return steim(r, out);
	for (i = 0; i < r->count; i++)
		switch (r->encoding)
		{
		case 1: case 32: out[i] = (int16_t)rd(p + (size_t)i * 2, 2, r->big); break;
		case 13: /* GEOSCOPE, 24 bits, and with an exponent of 3 or 4 bits */
		{
			const uint32_t x = rd(p + (size_t)i * 3, 3, r->big);
			out[i] = x & 0x800000 ? (double)x - 0x1000000 : x;
			break;
		}
		case 14: case 15:
		{
			const uint32_t x = rd(p + (size_t)i * 2, 2, r->big);
			out[i] = ((int)(x & 0xFFF) - 2048) / (double)(1 << (x >> 12 & (r->encoding == 14 ? 7 : 15)));
			break;
		}
		case 16: /* CDSN */
		{
			static const int gains[4] = {1, 4, 16, 128};
			const uint32_t x = rd(p + (size_t)i * 2, 2, r->big);
			out[i] = ((int)(x & 0x3FFF) - 8191) * gains[x >> 14];
			break;
		}
		case 30: /* SRO */
		{
			const uint32_t x = rd(p + (size_t)i * 2, 2, r->big);
			const int v = (int)(x & 0xFFF) - (x & 0x800 ? 4096 : 0);
			out[i] = ldexp(v, 10 - (int)(x >> 12));
			break;
		}
		case 3: out[i] = (int32_t)rd(p + (size_t)i * 4, 4, r->big); break;
		case 4: out[i] = rd_float(p + (size_t)i * 4, r->big); break;
		default: out[i] = rd_double(p + (size_t)i * 8, r->big); break;
		}
	return r->count;
}

/* ---- the picture ---- */

#define WIDTH 1280
#define LEFT 20
#define COLUMNS (WIDTH - 2 * LEFT)
#define MOST_CHANNELS 24
#define TOP 40
#define BOTTOM 40

typedef struct
{
	char id[64];
	double low[COLUMNS], high[COLUMNS]; /* of the curve, in each column */
	double end, last;                   /* the last sample, to be joined to the next */
	int begun;
} Channel;

/* Goes to the next record; 0 at the end */
static int next_record(const uint8_t *data, size_t size, size_t *at, Record *r)
{
	while (*at < size)
	{
		if (mseed_record(data + *at, size - *at, r))
		{
			*at += r->size;
			return 1;
		}
		/* something else, such as the headers of a whole SEED volume */
		*at += 64 - *at % 64;
	}
	return 0;
}

static void touch(Channel *c, int x, double v)
{
	if (x < 0 || x >= COLUMNS)
		return;
	c->low[x] = plot_min(c->low[x], v);
	c->high[x] = plot_max(c->high[x], v);
}

/* The curve between two samples; places are in columns */
static void join(Channel *c, double x0, double v0, double x1, double v1)
{
	int x = (int)floor(plot_max(x0, 0));
	touch(c, (int)floor(x1), v1);
	for (; x + 1 < x1 && x + 1 < COLUMNS; x++)
	{
		const double v = v0 + (v1 - v0) * (x + 1 - x0) / (x1 - x0);
		touch(c, x, v);
		touch(c, x + 1, v);
	}
}

static void date_text(char *s, size_t n, double t, double step, int whole)
{
	const double d = floor(t / 86400);
	const double left = t - d * 86400;
	const int h = (int)(left / 3600), m = (int)(left / 60) % 60;
	const double sec = left - h * 3600 - m * 60;
	if (whole)
	{
		/* from days to a date, with years that start in March */
		const long z = (long)d + 719468, era = (z >= 0 ? z : z - 146096) / 146097;
		const long doe = z - era * 146097, yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
		const long doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153, month = mp < 10 ? mp + 3 : mp - 9;
		snprintf(s, n, "%04ld-%02ld-%02ld %02d:%02d:%02d UTC", yoe + era * 400 + (month <= 2), month, doy - (153 * mp + 2) / 5 + 1, h, m, (int)sec);
	}
	else if (step >= 60)
		snprintf(s, n, "%02d:%02d", h, m);
	else if (step >= 1)
		snprintf(s, n, "%02d:%02d:%02d", h, m, (int)sec);
	else
		snprintf(s, n, "%02d:%02d:%06.3f", h, m, sec);
}

static double time_step(double range)
{
	static const double steps[] = {1, 2, 5, 10, 15, 30, 60, 120, 300, 600, 900, 1800, 3600, 7200, 10800, 21600, 43200, 86400};
	size_t i;
	if (range <= 8)
		return plot_step(range, 8);
	for (i = 0; i < sizeof(steps) / sizeof(steps[0]); i++)
		if (range / steps[i] <= 8)
			return steps[i];
	return 86400 * ceil(range / 86400 / 8);
}

static int by_id(const void *a, const void *b) { return strcmp(((const Channel *)a)->id, ((const Channel *)b)->id); }

int mseed_draw(const uint8_t *data, size_t size, unsigned char **rgb, unsigned int *width, unsigned int *height)
{
	Channel *channels;
	Record r;
	Plot plot;
	double from = INFINITY, to = -INFINITY, scale, step, t;
	double *samples;
	uint32_t most = 0, i;
	size_t at;
	int n = 0, left_out = 0, k, row, x;
	char s[128];

	*rgb = NULL;
	channels = calloc(MOST_CHANNELS, sizeof(Channel));
	if (!channels)
		return MSEED_ERR_MEMORY;
	for (at = 0; next_record(data, size, &at, &r);)
	{
		if (!r.count)
			continue;
		for (k = 0; k < n && strcmp(channels[k].id, r.id); k++)
			;
		if (k == MOST_CHANNELS)
		{
			left_out = 1;
			continue;
		}
		if (k == n)
			memcpy(channels[n++].id, r.id, sizeof(r.id));
		from = plot_min(from, r.start);
		to = plot_max(to, r.start + (r.count - 1) / r.rate);
		most = r.count > most ? r.count : most;
	}
	if (!n)
	{
		free(channels);
		return MSEED_ERR_EMPTY;
	}
	qsort(channels, (size_t)n, sizeof(Channel), by_id);
	if (!(to > from))
		to = from + 1;
	scale = (COLUMNS - 1) / (to - from);
	for (k = 0; k < n; k++)
		for (x = 0; x < COLUMNS; x++)
		{
			channels[k].low[x] = INFINITY;
			channels[k].high[x] = -INFINITY;
		}
	row = n <= 3 ? 200 : n <= 8 ? 120 : 70;
	plot.w = WIDTH;
	plot.h = (TOP + n * row + BOTTOM + 1) & ~1;
	samples = malloc((size_t)most * sizeof(double));
	plot.px = malloc((size_t)plot.w * (size_t)plot.h * 3);
	if (!samples || !plot.px)
	{
		free(samples);
		free(plot.px);
		free(channels);
		return MSEED_ERR_MEMORY;
	}

	for (at = 0; next_record(data, size, &at, &r);)
	{
		Channel *c;
		uint32_t got;
		if (!r.count)
			continue;
		for (k = 0; k < n && strcmp(channels[k].id, r.id); k++)
			;
		if (k == n)
			continue;
		c = &channels[k];
		got = mseed_samples(&r, samples);
		for (i = 0; i < got; i++)
		{
			const double when = r.start + i / r.rate;
			if (!isfinite(samples[i]))
			{
				c->begun = 0;
				continue;
			}
			/* a gap, or a record that is not in order, stays open */
			if (c->begun && when > c->end && when - c->end < 1.5 / r.rate)
				join(c, (c->end - from) * scale, c->last, (when - from) * scale, samples[i]);
			else
				touch(c, (int)((when - from) * scale), samples[i]);
			c->begun = 1;
			c->end = when;
			c->last = samples[i];
		}
	}
	free(samples);

	plot_clear(&plot, 0xFFFFFF);
	date_text(s, sizeof(s), from, 1, 1);
	if (left_out)
		snprintf(s + strlen(s), sizeof(s) - strlen(s), ", the first %d channels", MOST_CHANNELS);
	plot_text(&plot, LEFT, 12, s, 0x202020);
	step = time_step(to - from);
	for (i = 0, t = ceil(from / step) * step; t <= to && i < 12; t += step, i++)
	{
		x = LEFT + (int)((t - from) * scale);
		plot_box(&plot, x, TOP, 1, n * row, 0xE4E4E4);
		date_text(s, sizeof(s), t + 1e-6, step, 0);
		k = plot_text_width(s);
		if (x + k / 2 < WIDTH && x - k / 2 > 0)
			plot_text(&plot, x - k / 2, TOP + n * row + 12, s, 0x606060);
	}
	for (k = 0; k < n; k++)
	{
		const Channel *c = &channels[k];
		const int top = TOP + k * row, high = row - 36;
		double low = INFINITY, up = -INFINITY, y_scale;
		plot_box(&plot, LEFT, top, COLUMNS, 1, 0xB0B0B0);
		for (x = 0; x < COLUMNS; x++)
		{
			low = plot_min(low, c->low[x]);
			up = plot_max(up, c->high[x]);
		}
		if (!(up >= low))
			continue;
		snprintf(s, sizeof(s), "%s   %.6g to %.6g", c->id, low, up);
		plot_text(&plot, LEFT + 4, top + 8, s, 0x202020);
		y_scale = up > low ? (high - 1) / (up - low) : 0;
		for (x = 0; x < COLUMNS; x++)
		{
			double a, b;
			int y;
			if (c->high[x] < c->low[x])
				continue;
			/* one pixel thick at least, with soft ends */
			a = top + 30 + (y_scale > 0 ? (up - c->high[x]) * y_scale : high / 2.0);
			b = top + 31 + (y_scale > 0 ? (up - c->low[x]) * y_scale : high / 2.0);
			for (y = (int)a; y < b; y++)
				plot_mix(&plot, LEFT + x, y, 0x1F5FA8, plot_min(b, y + 1) - plot_max(a, y));
		}
	}
	plot_box(&plot, LEFT, TOP + n * row, COLUMNS, 1, 0xB0B0B0);
	free(channels);
	*rgb = plot.px;
	*width = (unsigned int)plot.w;
	*height = (unsigned int)plot.h;
	return MSEED_OK;
}
